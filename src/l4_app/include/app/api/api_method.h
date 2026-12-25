// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/enum_set.h"
#include "infra/json_in.h"
#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"

namespace mister::app::api {

enum class ApiMethod : std::uint8_t {
    Hello,
    StateGet,
    StateSubscribe,
    CoreLoad,
    CoreLaunch,
    CoreReset,
    MediaLoad,
    MediaMount,
    MediaUnmount,
    MenuOpen,
    MenuClose,
    ScreenshotTake,
    AudioVolume,
    kCount,
};

struct ApiMethodRow {
    ApiMethod method;
    std::string_view name;
};

inline constexpr auto kApiMethods = std::to_array<ApiMethodRow>({
    {ApiMethod::Hello, "hello"},
    {ApiMethod::StateGet, "state.get"},
    {ApiMethod::StateSubscribe, "state.subscribe"},
    {ApiMethod::CoreLoad, "core.load"},
    {ApiMethod::CoreLaunch, "core.launch"},
    {ApiMethod::CoreReset, "core.reset"},
    {ApiMethod::MediaLoad, "media.load"},
    {ApiMethod::MediaMount, "media.mount"},
    {ApiMethod::MediaUnmount, "media.unmount"},
    {ApiMethod::MenuOpen, "menu.open"},
    {ApiMethod::MenuClose, "menu.close"},
    {ApiMethod::ScreenshotTake, "screenshot.take"},
    {ApiMethod::AudioVolume, "audio.volume"},
});
static_assert(infra::rows_are_ordinal(kApiMethods, &ApiMethodRow::method));

enum class ApiTopic : std::uint8_t { Core, Media, Menu, Timing, Notice, kCount };

struct ApiTopicRow {
    ApiTopic topic;
    std::string_view name;
};

inline constexpr auto kApiTopics = std::to_array<ApiTopicRow>({
    {ApiTopic::Core, "core"},
    {ApiTopic::Media, "media"},
    {ApiTopic::Menu, "menu"},
    {ApiTopic::Timing, "timing"},
    {ApiTopic::Notice, "notice"},
});
static_assert(infra::rows_are_ordinal(kApiTopics, &ApiTopicRow::topic));
using ApiTopicSet = infra::EnumSet<ApiTopic>;

[[nodiscard]] constexpr std::string_view name(ApiTopic topic) noexcept {
    return kApiTopics[infra::ordinal(topic)].name;
}

[[nodiscard]] inline std::optional<ApiMethod> method_named(const infra::JsonText& text) noexcept {
    for (const ApiMethodRow& row : kApiMethods)
        if (text.equals(row.name))
            return row.method;
    return std::nullopt;
}

[[nodiscard]] inline std::optional<ApiTopic> topic_named(const infra::JsonText& text) noexcept {
    for (const ApiTopicRow& row : kApiTopics)
        if (text.equals(row.name))
            return row.topic;
    return std::nullopt;
}

}
