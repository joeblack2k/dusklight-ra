#pragma once

#include "protocol/catalog_protocol.hpp"
#include "session_orchestrator.hpp"

#include "mods/svc/http.h"

#include <cstdint>
#include <memory>

namespace dusk::ra::core {

class CatalogTransport {
 public:
  CatalogTransport(SessionOrchestrator& orchestrator, ModContext* context,
                   const HttpService& http) noexcept;
  ~CatalogTransport();
  CatalogTransport(const CatalogTransport&) = delete;
  CatalogTransport& operator=(const CatalogTransport&) = delete;

  bool submit(CatalogEpoch epoch) noexcept;
  bool ready() const noexcept { return static_cast<bool>(dispatch_); }
  void invalidate() noexcept;
  void shutdown() noexcept;

 private:
  struct DispatchState;
  struct DispatchRegistry;
  static DispatchRegistry& registry();
  static void on_http_completion(ModContext*, HttpRequestHandle,
                                 const HttpResponseView*, void*) noexcept;

  SessionOrchestrator& orchestrator_;
  ModContext* const context_;
  const HttpService& http_;
  std::shared_ptr<DispatchState> dispatch_;
};

}  // namespace dusk::ra::core
