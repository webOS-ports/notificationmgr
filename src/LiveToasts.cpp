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

#include "LiveToasts.h"

#include <algorithm>
#include <string>

namespace
{

std::string stringField(const pbnjson::JValue &v, const char *key)
{
    return v[key].isString() ? v[key].asString() : std::string();
}

bool sameToast(const pbnjson::JValue &a, const pbnjson::JValue &b)
{
    return stringField(a, "sourceId") == stringField(b, "sourceId") &&
           stringField(a, "message") == stringField(b, "message") &&
           stringField(a, "type") == stringField(b, "type");
}

} // namespace

bool LiveToasts::isListed(const pbnjson::JValue &toast)
{
    if (!toast.isObject() || toast.hasKey("toastAction"))
        return false;
    if (!toast["timestamp"].isString() || toast["timestamp"].asString().empty())
        return false;
    std::string type = stringField(toast, "type");
    return !type.empty() && type != "light";
}

void LiveToasts::posted(const pbnjson::JValue &toast)
{
    if (!isListed(toast))
        return;

    // A repeat takes the place of the one it repeats, at the end.
    m_toasts.erase(std::remove_if(m_toasts.begin(), m_toasts.end(),
                                  [&](const pbnjson::JValue &t) { return sameToast(t, toast); }),
                   m_toasts.end());

    // A copy: the caller goes on to add returnValue to its own.
    m_toasts.push_back(toast.duplicate());

    // One at a time, so never more than one over.
    if (m_toasts.size() > kMaxToasts)
        m_toasts.erase(m_toasts.begin());
}

void LiveToasts::action(const pbnjson::JValue &message)
{
    if (!message.isObject() || !message["toastAction"].isString())
        return;

    std::string act = message["toastAction"].asString();
    pbnjson::JValue info = message["toastInfo"];
    if (act == "close") {
        if (info.isObject() && info["timestamp"].isString())
            close(info["timestamp"].asString());
    } else if (act == "closeAll") {
        closeAll(info.isObject() ? info["sourceId"] : pbnjson::JValue());
    }
}

void LiveToasts::close(const std::string &timestamp)
{
    m_toasts.erase(std::remove_if(m_toasts.begin(), m_toasts.end(),
                                  [&](const pbnjson::JValue &t) { return stringField(t, "timestamp") == timestamp; }),
                   m_toasts.end());
}

// As the shell's toast model reads it: no sourceId means every toast.
void LiveToasts::closeAll(const pbnjson::JValue &sourceId)
{
    if (!sourceId.isString()) {
        m_toasts.clear();
        return;
    }
    std::string source = sourceId.asString();
    m_toasts.erase(std::remove_if(m_toasts.begin(), m_toasts.end(),
                                  [&](const pbnjson::JValue &t) { return stringField(t, "sourceId") == source; }),
                   m_toasts.end());
}

void LiveToasts::dropExpired(int64_t nowSeconds)
{
    m_toasts.erase(std::remove_if(m_toasts.begin(), m_toasts.end(),
                                  [&](const pbnjson::JValue &t) {
                                      pbnjson::JValue expire = t["schedule"]["expire"];
                                      return expire.isNumber() && expire.asNumber<int64_t>() <= nowSeconds;
                                  }),
                   m_toasts.end());
}

std::vector<pbnjson::JValue> LiveToasts::replay(int64_t nowSeconds)
{
    dropExpired(nowSeconds);

    std::vector<pbnjson::JValue> out;
    out.reserve(m_toasts.size());
    for (const pbnjson::JValue &t : m_toasts) {
        pbnjson::JValue copy = t.duplicate();
        copy.put("replayed", true);
        copy.put("returnValue", true);
        out.push_back(copy);
    }
    return out;
}
