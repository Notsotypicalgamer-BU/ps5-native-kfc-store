#pragma once

#include <cstdint>
#include <string>

namespace homebrew_tab {

// Read-only view of what the console believes is installed versus what is
// actually on disk. Served over the LAN so the paired backend can classify a
// product as installed, orphaned (files left behind) or broken (registered
// without files).
std::string store_app_registry_json();

// Starts a minimal HTTP listener (default 0.0.0.0:19183) answering
// GET /registry with store_app_registry_json(). Returns false when the port
// cannot be bound; the caller continues without it.
bool start_store_app_registry_listener(std::uint16_t port = 19183);

// One-shot probe of the registration APIs (writes /data/KfcStoreProbe/appinst-probe.txt).
void write_appinst_probe(const char *installed_id, const char *orphan_id);

}  // namespace homebrew_tab
