// Copyright (c) 2026 Herman van Hazendonk <github.com@herrie.org>
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// SPDX-License-Identifier: Apache-2.0

/*
 * The toasts on screen, handed again to a shell that subscribes after a
 * restart (LiveToasts).
 */

#include "check.h"

#include <LiveToasts.h>

#include <pbnjson.hpp>

#include <string>

namespace
{

const int64_t kNow = 1800000000;

pbnjson::JValue toast(const char *source, const char *timestamp, const char *message,
                      const char *type = "standard", int64_t expire = kNow + 3600)
{
    pbnjson::JValue t = pbnjson::Object();
    t.put("sourceId", source);
    t.put("timestamp", timestamp);
    t.put("message", message);
    if (type)
        t.put("type", type);
    pbnjson::JValue schedule = pbnjson::Object();
    schedule.put("expire", expire);
    t.put("schedule", schedule);
    return t;
}

pbnjson::JValue close(const char *timestamp)
{
    return pbnjson::JDomParser::fromString(
        std::string(R"({"toastAction":"close","toastInfo":{"timestamp":")") + timestamp + "\"}}");
}

std::string timestamps(LiveToasts &live)
{
    std::string out;
    for (const pbnjson::JValue &t : live.replay(kNow))
        out += (out.empty() ? "" : ",") + t["timestamp"].asString();
    return out;
}

} // namespace

TEST(LiveToasts, replaysWhatWasPostedInOrder)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.posted(toast("b", "2", "two"));
    CHECK_EQ(timestamps(live), std::string("1,2"));
}

// The shell lists it without a banner or a sound, and reads the payload as
// any other toast's.
TEST(LiveToasts, replayedToastsSaySo)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    std::vector<pbnjson::JValue> out = live.replay(kNow);
    CHECK_EQ(out.size(), static_cast<size_t>(1));
    CHECK(out[0]["replayed"].asBool());
    CHECK(out[0]["returnValue"].asBool());
    CHECK_EQ(out[0]["message"].asString(), std::string("one"));
}

// Replaying twice - two shells, or one restarted twice - hands out the same.
TEST(LiveToasts, replayKeepsTheToasts)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.replay(kNow);
    CHECK_EQ(timestamps(live), std::string("1"));
    CHECK(live.replay(kNow)[0]["replayed"].asBool());
}

// What is kept is a copy: the caller adds returnValue to its own and posts it.
TEST(LiveToasts, keepsACopy)
{
    LiveToasts live;
    pbnjson::JValue t = toast("a", "1", "one");
    live.posted(t);
    t.put("message", "changed");
    CHECK_EQ(live.replay(kNow)[0]["message"].asString(), std::string("one"));
}

TEST(LiveToasts, lightAndUntypedToastsAreNotKept)
{
    LiveToasts live;
    live.posted(toast("a", "1", "banner", "light"));
    live.posted(toast("a", "2", "banner", nullptr));
    live.posted(toast("a", "3", "banner", ""));
    CHECK_EQ(live.size(), static_cast<size_t>(0));
}

TEST(LiveToasts, aToastWithoutATimestampIsNotKept)
{
    LiveToasts live;
    pbnjson::JValue t = toast("a", "1", "one");
    t.remove("timestamp");
    live.posted(t);
    CHECK_EQ(live.size(), static_cast<size_t>(0));
}

// postToastNotification carries closes too; they are not toasts.
TEST(LiveToasts, aToastActionIsNotAToast)
{
    LiveToasts live;
    pbnjson::JValue c = close("1");
    c.put("type", "standard");
    live.posted(c);
    CHECK_EQ(live.size(), static_cast<size_t>(0));
}

TEST(LiveToasts, closeTakesTheOneToast)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.posted(toast("a", "2", "two"));
    live.action(close("1"));
    CHECK_EQ(timestamps(live), std::string("2"));
}

TEST(LiveToasts, closeOfAnUnknownToastChangesNothing)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.action(close("9"));
    live.action(pbnjson::JDomParser::fromString(R"({"toastAction":"close"})"));
    live.action(pbnjson::JDomParser::fromString(R"({"toastAction":"close","toastInfo":{"timestamp":1}})"));
    CHECK_EQ(timestamps(live), std::string("1"));
}

TEST(LiveToasts, closeAllTakesTheSourcesToasts)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.posted(toast("b", "2", "two"));
    live.posted(toast("a", "3", "three"));
    live.action(pbnjson::JDomParser::fromString(R"({"toastAction":"closeAll","toastInfo":{"sourceId":"a"}})"));
    CHECK_EQ(timestamps(live), std::string("2"));
}

// As the shell's toast model reads a closeAll without a sourceId.
TEST(LiveToasts, closeAllWithoutASourceTakesEverything)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.posted(toast("b", "2", "two"));
    live.action(pbnjson::JDomParser::fromString(R"({"toastAction":"closeAll"})"));
    CHECK_EQ(live.size(), static_cast<size_t>(0));
}

TEST(LiveToasts, unknownActionsChangeNothing)
{
    LiveToasts live;
    live.posted(toast("a", "1", "one"));
    live.action(pbnjson::JDomParser::fromString(R"({"toastAction":"open","toastInfo":{"timestamp":"1"}})"));
    live.action(pbnjson::JDomParser::fromString(R"({"toastAction":3})"));
    live.action(pbnjson::JValue());
    CHECK_EQ(timestamps(live), std::string("1"));
}

// The shell's toast model drops the row a repeat repeats and lists the
// repeat last; one row here too, the newest, where the shell has it.
TEST(LiveToasts, aRepeatTakesThePlaceOfTheToastItRepeats)
{
    LiveToasts live;
    live.posted(toast("a", "1", "same"));
    live.posted(toast("b", "2", "other"));
    live.posted(toast("a", "3", "same"));
    CHECK_EQ(timestamps(live), std::string("2,3"));
}

TEST(LiveToasts, aDifferentTypeIsNoRepeat)
{
    LiveToasts live;
    live.posted(toast("a", "1", "same", "standard"));
    live.posted(toast("a", "2", "same", "sticky"));
    CHECK_EQ(timestamps(live), std::string("1,2"));
}

// Expired while no shell was there to close it.
TEST(LiveToasts, expiredToastsAreNotReplayed)
{
    LiveToasts live;
    live.posted(toast("a", "1", "old", "standard", kNow - 1));
    live.posted(toast("a", "2", "now", "standard", kNow));
    live.posted(toast("a", "3", "later", "standard", kNow + 1));
    CHECK_EQ(timestamps(live), std::string("3"));
    CHECK_EQ(live.size(), static_cast<size_t>(1));
}

TEST(LiveToasts, aToastWithoutAScheduleDoesNotExpire)
{
    LiveToasts live;
    pbnjson::JValue t = toast("a", "1", "one");
    t.remove("schedule");
    live.posted(t);
    CHECK_EQ(timestamps(live), std::string("1"));
}

TEST(LiveToasts, keepsTheNewestWhenFull)
{
    LiveToasts live;
    for (size_t i = 0; i < LiveToasts::kMaxToasts + 5; ++i) {
        std::string n = std::to_string(i);
        live.posted(toast("a", n.c_str(), n.c_str()));
    }
    CHECK_EQ(live.size(), LiveToasts::kMaxToasts);
    std::vector<pbnjson::JValue> out = live.replay(kNow);
    CHECK_EQ(out.front()["timestamp"].asString(), std::string("5"));
    CHECK_EQ(out.back()["timestamp"].asString(), std::to_string(LiveToasts::kMaxToasts + 4));
}
