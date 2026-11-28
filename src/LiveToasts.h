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

#ifndef __LIVE_TOASTS_H__
#define __LIVE_TOASTS_H__

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <pbnjson.hpp>

/*
 * The toasts the shell is showing in its list: posted to getToastNotification
 * and not closed since.
 *
 * A toast goes to the subscribers once, when it is posted, and the shell kept
 * the only copy. A shell that restarted subscribed again and got nothing back,
 * so every notification on screen was gone though nobody had closed it. A new
 * subscriber now gets these first, each marked "replayed": true so that the
 * shell lists it without a banner or a sound.
 *
 * In memory only: a reboot clears the list, as it clears the shell's. The
 * toast history in db8 is a separate thing - "persistent" toasts only, kept
 * across reboots, and not told when the shell closes one.
 *
 * Only toasts the shell lists are kept: a "light" toast, or one with no type,
 * is a banner and nothing else, and no one closes it, so it would stay here
 * for good. A toast that repeats one that is here (same source, message and
 * type) takes its place, as the shell's toast model replaces the row.
 */
class LiveToasts
{
public:
    static const size_t kMaxToasts = 256;

    //! A toast posted to the subscribers. Messages that are not a toast (a
    //! toastAction) are left to close() and closeAll().
    void posted(const pbnjson::JValue &toast);

    //! A toastAction message posted to the subscribers: "close" by
    //! timestamp, "closeAll" by sourceId or all of them.
    void action(const pbnjson::JValue &message);

    //! The toasts to hand a new subscriber, oldest first, each with
    //! "replayed": true. Those whose schedule.expire (seconds) is at or
    //! before nowSeconds are dropped: the shell closes a toast when it
    //! expires, and one that expired while no shell was there has had no
    //! such close.
    std::vector<pbnjson::JValue> replay(int64_t nowSeconds);

    size_t size() const { return m_toasts.size(); }

    static bool isListed(const pbnjson::JValue &toast);

private:
    void close(const std::string &timestamp);
    void closeAll(const pbnjson::JValue &sourceId);
    void dropExpired(int64_t nowSeconds);

    std::vector<pbnjson::JValue> m_toasts;
};

#endif
