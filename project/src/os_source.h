#ifndef NANO_EDR_SOURCES_H
#define NANO_EDR_SOURCES_H

#include "event_source.h"
#include "os_handle.h"

namespace nano_edr {

class OsSource : public IEventSource {
 public:
    explicit OsSource(OsHandle handle);

    void Run(IEventHandler* handler) override;

    static void Trampoline(const os_event* ev, void* ctx) noexcept;

    OsHandle* os() override { return &handle_; }

 private:
    OsHandle handle_;
};

}  // namespace nano_edr

#endif  // NANO_EDR_SOURCES_H