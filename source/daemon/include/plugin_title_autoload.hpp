/* Copyright (C) 2026 OnionHEN / LightningMods
 *
 * Per-title plugin autoload, the `plugins.ini` layout nexHEN, etaHEN and
 * GoldHEN users already know: a `[DEFAULT]` section applies to every launch,
 * and a section named with a 9-character Title ID applies to that game.
 */
#pragma once

#include <cstddef>
#include <string_view>

namespace onion::daemon::plugin_title_autoload {

/**
 * Start the plugins requested for this Title ID.
 *
 * Called from the Big App lifecycle dispatcher, so the work runs on a detached
 * thread and this call returns at once. A pass already in flight makes the new
 * one a no-op instead of queueing behind it.
 */
void on_big_app_started(std::string_view title_id) noexcept;

/**
 * Synchronous pass: read `/data/HyperHEN/plugins.ini`, resolve the entries for
 * `title_id` plus `[DEFAULT]` against the installed plugins, and start the ones
 * that are not running. Returns how many launches were issued.
 */
std::size_t run_for_title(std::string_view title_id) noexcept;

} // namespace onion::daemon::plugin_title_autoload
