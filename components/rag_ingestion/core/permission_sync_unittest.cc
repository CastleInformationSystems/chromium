// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/permission_sync.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "base/values.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace rag_ingestion {
namespace {

using Queue = PermissionWriteQueue;

// A request the queue sent, waiting for the test to answer it.
struct Request {
  GURL site;
  SitePermission permission;
  Queue::SendCallback done;
};

class PermissionWriteQueueTest : public testing::Test {
 protected:
  PermissionWriteQueueTest() {
    RegisterPermissionSyncPrefs(prefs_.registry());
    CreateQueue();
  }

  void CreateQueue() {
    queue_ = std::make_unique<Queue>(
        &prefs_, base::BindRepeating(&PermissionWriteQueueTest::Send,
                                     base::Unretained(this)));
  }

  void Send(const GURL& site,
            SitePermission permission,
            Queue::SendCallback done) {
    if (answer_at_once_) {
      std::move(done).Run(*answer_at_once_);
      ++answered_at_once_;
      return;
    }
    requests_.push_back({site, permission, std::move(done)});
  }

  // Answers the oldest request.
  Request Answer(bool recorded) {
    EXPECT_FALSE(requests_.empty());
    Request request = std::move(requests_.front());
    requests_.erase(requests_.begin());
    std::move(request.done).Run(recorded);
    return request;
  }

  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
  TestingPrefServiceSimple prefs_;
  std::unique_ptr<Queue> queue_;
  std::vector<Request> requests_;
  std::optional<bool> answer_at_once_;
  int answered_at_once_ = 0;

  const GURL site_{"https://mail.example/"};
  const GURL other_site_{"https://news.example/"};
};

TEST_F(PermissionWriteQueueTest, ForgetsAChoiceOnceTheBackendRecordsIt) {
  queue_->Add(site_, SitePermission::kAllowed);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(site_, requests_[0].site);
  EXPECT_EQ(SitePermission::kAllowed, requests_[0].permission);
  EXPECT_EQ(SitePermission::kAllowed, queue_->GetPending(site_));

  Answer(/*recorded=*/true);
  EXPECT_FALSE(queue_->GetPending(site_));
  EXPECT_TRUE(prefs_.GetDict(kPendingPermissionWritesPref).empty());
}

// Allowing and then quickly denying a site must leave it denied: the deny
// waits for the allow's answer rather than racing it to the backend.
TEST_F(PermissionWriteQueueTest, OneRequestPerSiteInTheOrderChosen) {
  queue_->Add(site_, SitePermission::kAllowed);
  queue_->Add(site_, SitePermission::kDenied);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(SitePermission::kDenied, queue_->GetPending(site_));

  EXPECT_EQ(SitePermission::kAllowed, Answer(true).permission);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(SitePermission::kDenied, requests_[0].permission);
  EXPECT_EQ(SitePermission::kDenied, queue_->GetPending(site_));

  Answer(true);
  EXPECT_TRUE(requests_.empty());
  EXPECT_FALSE(queue_->GetPending(site_));
}

TEST_F(PermissionWriteQueueTest, OnlyTheLatestOfSeveralChoicesFollows) {
  queue_->Add(site_, SitePermission::kAllowed);
  queue_->Add(site_, SitePermission::kDenied);
  queue_->Add(site_, SitePermission::kUndecided);
  Answer(true);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(SitePermission::kUndecided, Answer(true).permission);
  EXPECT_TRUE(requests_.empty());
}

TEST_F(PermissionWriteQueueTest, ChangingBackDuringARequestSendsNothingMore) {
  queue_->Add(site_, SitePermission::kAllowed);
  queue_->Add(site_, SitePermission::kDenied);
  queue_->Add(site_, SitePermission::kAllowed);
  Answer(true);
  EXPECT_TRUE(requests_.empty());
  EXPECT_FALSE(queue_->GetPending(site_));
}

TEST_F(PermissionWriteQueueTest, SitesDontWaitForEachOther) {
  queue_->Add(site_, SitePermission::kAllowed);
  queue_->Add(other_site_, SitePermission::kDenied);
  ASSERT_EQ(2u, requests_.size());
  EXPECT_EQ(other_site_, requests_[1].site);
}

// A newer choice goes at once even if the older one failed: it may have
// reached the backend all the same, and the newer one must come after it.
TEST_F(PermissionWriteQueueTest, ANewerChoiceFollowsAFailedOne) {
  queue_->Add(site_, SitePermission::kAllowed);
  queue_->Add(site_, SitePermission::kDenied);
  Answer(/*recorded=*/false);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(SitePermission::kDenied, requests_[0].permission);
}

TEST_F(PermissionWriteQueueTest, AFailedChoiceIsKeptAndSentAgain) {
  queue_->Add(site_, SitePermission::kDenied);
  Answer(false);
  EXPECT_EQ(SitePermission::kDenied, queue_->GetPending(site_));
  EXPECT_TRUE(requests_.empty());

  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(SitePermission::kDenied, requests_[0].permission);
  Answer(false);

  // The wait doubles.
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  EXPECT_TRUE(requests_.empty());
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  ASSERT_EQ(1u, requests_.size());

  Answer(true);
  EXPECT_FALSE(queue_->GetPending(site_));
  task_environment_.FastForwardBy(Queue::kMaxRetryDelay * 2);
  EXPECT_TRUE(requests_.empty());
}

TEST_F(PermissionWriteQueueTest, TheWaitStopsGrowing) {
  queue_->Add(site_, SitePermission::kDenied);
  Answer(false);
  base::TimeDelta delay = Queue::kFirstRetryDelay;
  for (int i = 0; i < 10; ++i) {
    task_environment_.FastForwardBy(delay);
    ASSERT_EQ(1u, requests_.size()) << "attempt " << i;
    Answer(false);
    delay = std::min(delay * 2, Queue::kMaxRetryDelay);
  }
  EXPECT_EQ(Queue::kMaxRetryDelay, delay);
}

TEST_F(PermissionWriteQueueTest, AnsweringRestartsTheWaitAtItsShortest) {
  queue_->Add(site_, SitePermission::kDenied);
  Answer(false);
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  Answer(false);
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay * 2);
  Answer(true);

  queue_->Add(other_site_, SitePermission::kDenied);
  Answer(false);
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  EXPECT_EQ(1u, requests_.size());
}

TEST_F(PermissionWriteQueueTest, SurvivesARestart) {
  queue_->Add(site_, SitePermission::kDenied);
  // The browser quits before the backend answers.
  requests_.clear();
  queue_.reset();

  CreateQueue();
  EXPECT_EQ(SitePermission::kDenied, queue_->GetPending(site_));
  EXPECT_TRUE(requests_.empty());
  queue_->SendAll();
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(site_, requests_[0].site);
  EXPECT_EQ(SitePermission::kDenied, requests_[0].permission);
}

TEST_F(PermissionWriteQueueTest, SendAllSendsWithoutWaitingForTheRetry) {
  queue_->Add(site_, SitePermission::kAllowed);
  Answer(false);
  queue_->SendAll();
  ASSERT_EQ(1u, requests_.size());
  Answer(true);
  // The retry that was due finds nothing to send.
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  EXPECT_TRUE(requests_.empty());
}

TEST_F(PermissionWriteQueueTest, SendAllDropsWhatItCantRead) {
  {
    ScopedDictPrefUpdate update(&prefs_, kPendingPermissionWritesPref);
    update->Set("not a url", "allowed");
    update->Set(other_site_.spec(), "sometimes");
    update->Set(site_.spec(), "denied");
  }
  queue_->SendAll();
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(site_, requests_[0].site);
  EXPECT_EQ(1u, prefs_.GetDict(kPendingPermissionWritesPref).size());
}

TEST_F(PermissionWriteQueueTest, ASenderThatFailsAtOnceIsRetriedLater) {
  // As when nobody is signed in: the request fails before it's sent.
  answer_at_once_ = false;
  queue_->Add(site_, SitePermission::kDenied);
  EXPECT_EQ(1, answered_at_once_);
  EXPECT_EQ(SitePermission::kDenied, queue_->GetPending(site_));

  answer_at_once_ = true;
  task_environment_.FastForwardBy(Queue::kFirstRetryDelay);
  EXPECT_EQ(2, answered_at_once_);
  EXPECT_FALSE(queue_->GetPending(site_));
}

TEST_F(PermissionWriteQueueTest, WhenSentWaitsForTheBackend) {
  queue_->Add(site_, SitePermission::kAllowed);
  base::test::TestFuture<bool> sent;
  queue_->WhenSent(site_, sent.GetCallback());
  EXPECT_EQ(1u, requests_.size());
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(sent.IsReady());

  Answer(true);
  EXPECT_TRUE(sent.Get());
}

TEST_F(PermissionWriteQueueTest, WhenSentWaitsForTheLatestChoice) {
  queue_->Add(site_, SitePermission::kAllowed);
  base::test::TestFuture<bool> sent;
  queue_->WhenSent(site_, sent.GetCallback());
  queue_->Add(site_, SitePermission::kDenied);
  Answer(true);
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(sent.IsReady());
  Answer(true);
  EXPECT_TRUE(sent.Get());
}

TEST_F(PermissionWriteQueueTest, WhenSentReportsAFailure) {
  queue_->Add(site_, SitePermission::kAllowed);
  base::test::TestFuture<bool> sent;
  queue_->WhenSent(site_, sent.GetCallback());
  Answer(false);
  EXPECT_FALSE(sent.Get());
  EXPECT_EQ(SitePermission::kAllowed, queue_->GetPending(site_));
}

TEST_F(PermissionWriteQueueTest, WhenSentSendsAtOnceInsteadOfAtTheRetry) {
  queue_->Add(site_, SitePermission::kAllowed);
  Answer(false);
  base::test::TestFuture<bool> sent;
  queue_->WhenSent(site_, sent.GetCallback());
  ASSERT_EQ(1u, requests_.size());
  Answer(true);
  EXPECT_TRUE(sent.Get());
}

TEST_F(PermissionWriteQueueTest, WhenSentWithNothingWaiting) {
  base::test::TestFuture<bool> sent;
  queue_->WhenSent(site_, sent.GetCallback());
  EXPECT_FALSE(sent.IsReady());  // Never from inside the call.
  EXPECT_TRUE(sent.Get());
  EXPECT_TRUE(requests_.empty());
}

TEST_F(PermissionWriteQueueTest, VersionChangesWithEachChoice) {
  const uint64_t before = queue_->GetVersion(site_);
  const uint64_t other_before = queue_->GetVersion(other_site_);
  queue_->Add(site_, SitePermission::kAllowed);
  const uint64_t after = queue_->GetVersion(site_);
  EXPECT_GT(after, before);
  EXPECT_EQ(other_before, queue_->GetVersion(other_site_));

  // Not when the backend answers: the choice is still newer than what was
  // asked before it.
  Answer(true);
  EXPECT_EQ(after, queue_->GetVersion(site_));

  queue_->Clear();
  EXPECT_GT(queue_->GetVersion(site_), after);
  EXPECT_GT(queue_->GetVersion(other_site_), other_before);
}

// Another user signed in: what the last one chose is theirs, not this one's.
TEST_F(PermissionWriteQueueTest, ClearForgetsChoicesAndLateAnswers) {
  queue_->Add(site_, SitePermission::kAllowed);
  queue_->Add(other_site_, SitePermission::kDenied);
  Answer(false);  // site_'s, which is now waiting to be retried.
  base::test::TestFuture<bool> sent;
  queue_->WhenSent(other_site_, sent.GetCallback());

  queue_->Clear();
  EXPECT_FALSE(queue_->GetPending(site_));
  EXPECT_FALSE(queue_->GetPending(other_site_));
  EXPECT_FALSE(sent.Get());

  // The old user's request answers late: nothing follows from it.
  Answer(true);
  task_environment_.FastForwardBy(Queue::kMaxRetryDelay);
  EXPECT_TRUE(requests_.empty());

  // The new user's choices go at once.
  queue_->Add(other_site_, SitePermission::kAllowed);
  ASSERT_EQ(1u, requests_.size());
  EXPECT_EQ(SitePermission::kAllowed, requests_[0].permission);
}

TEST(ClaimPermissionsForUserTest, BelongToOneUserAtATime) {
  TestingPrefServiceSimple prefs;
  RegisterPermissionSyncPrefs(prefs.registry());

  // Nobody signed in: nothing to compare with.
  EXPECT_TRUE(ClaimPermissionsForUser(&prefs, ""));
  EXPECT_EQ("", prefs.GetString(kPermissionsOwnerPref));

  // Settings from before owners were recorded go to the first user.
  EXPECT_TRUE(ClaimPermissionsForUser(&prefs, "user-a"));
  EXPECT_EQ("user-a", prefs.GetString(kPermissionsOwnerPref));
  EXPECT_TRUE(ClaimPermissionsForUser(&prefs, "user-a"));
  EXPECT_TRUE(ClaimPermissionsForUser(&prefs, ""));

  EXPECT_FALSE(ClaimPermissionsForUser(&prefs, "user-b"));
  EXPECT_EQ("user-b", prefs.GetString(kPermissionsOwnerPref));
  EXPECT_TRUE(ClaimPermissionsForUser(&prefs, "user-b"));

  EXPECT_FALSE(ClaimPermissionsForUser(&prefs, "user-a"));
}

}  // namespace
}  // namespace rag_ingestion
