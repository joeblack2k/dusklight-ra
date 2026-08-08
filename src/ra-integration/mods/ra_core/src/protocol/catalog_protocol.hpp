#pragma once

#include "catalog_state.hpp"
#include "protocol/raw_catalog_enums.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace dusk::ra::core::protocol {

inline constexpr std::uint32_t kCatalogGameId = 3934;

struct CatalogAccountView {
  std::string_view username;
  std::string_view api_token;
};

struct CatalogRequest {
  std::string url;
  std::string content_type;
  std::string post_data;
  ~CatalogRequest();
  CatalogRequest() = default;
  CatalogRequest(const CatalogRequest&) = delete;
  CatalogRequest& operator=(const CatalogRequest&) = delete;
  CatalogRequest(CatalogRequest&&) noexcept = default;
  CatalogRequest& operator=(CatalogRequest&&) noexcept = default;
};

enum class CatalogProtocolResult {
  Ok,
  InvalidArgument,
  RequestBuildFailed,
  InvalidRequest,
  InvalidResponse,
  SnapshotInvalid,
  SnapshotTooLarge,
  AllocationFailure,
};

bool valid_fetch_game_sets_post_data(std::string_view post_data) noexcept;
CatalogProtocolResult build_fetch_game_sets_request(CatalogAccountView account,
                                                    CatalogRequest& request) noexcept;
CatalogProtocolResult parse_fetch_game_sets_response(int http_status, std::string_view body,
                                                     CatalogSnapshot& snapshot) noexcept;

}  // namespace dusk::ra::core::protocol
