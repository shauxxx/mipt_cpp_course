#include "os_source.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

#include "event.h"

namespace nano_edr {

namespace {
constexpr std::uint32_t kWaitMs = 100;

Event ConvertOsEventToEvent(const os_event* ev) {
    EventParts parts;
    parts.ts = std::to_string(ev->ts);
    parts.type = ev->type != nullptr ? ev->type : "";
    parts.pid = ev->pid == 0 ? "" : std::to_string(ev->pid);
    for (std::size_t i = 0; i < ev->field_count; ++i) {
        const os_kv& kv = ev->fields[i];
        parts.fields.push_back(Field{kv.key != nullptr ? kv.key : "", kv.value != nullptr ? kv.value : ""});
    }
    return Event(std::move(parts));
}
}  // namespace

OsSource::OsSource(OsHandle handle) : handle_(std::move(handle)) {}

void OsSource::Run(IEventHandler* handler) {
    const auto subscribed = handle_.Subscribe(&OsSource::Trampoline, handler);
    if (!subscribed) {
        throw std::runtime_error(subscribed.error().Message());
    }
    const auto started = handle_.Start();
    if (!started) {
        throw std::runtime_error(started.error().Message());
    }

    while (true) {
        const auto outcome = handle_.Wait(kWaitMs);
        if (!outcome) {
            throw std::runtime_error(outcome.error().Message());
        }
        if (*outcome == WaitOutcome::kFinished) {
            break;
        }
        handler->OnTick();
    }
}

void OsSource::Trampoline(const os_event* ev, void* ctx) noexcept {
    if (ev == nullptr || ctx == nullptr) {
        return;
    }
    auto* self = static_cast<IEventHandler*>(ctx);
    try {
        const Event event = ConvertOsEventToEvent(ev);
        self->HandleEvent(event);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "событие ts=%llu пропущено: %s\n",
                     static_cast<unsigned long long>(ev->ts), e.what());
        self->OnBroken();
    } catch (...) {
        std::fprintf(stderr, "событие ts=%llu пропущено: неизвестная ошибка\n",
                     static_cast<unsigned long long>(ev->ts));
        self->OnBroken();
    }
}

}  // namespace nano_edr