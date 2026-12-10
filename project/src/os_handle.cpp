#include "os_handle.h"

#include <cstdint>
#include <expected>
#include <string>
#include <utility>

#include "os_error.h"

namespace nano_edr {

namespace {

std::expected<void, OsError> Check(os_status status, std::string context) {
    if (status != OS_OK) {
        return std::unexpected(MakeOsError(status, std::move(context)));
    }
    return {};
}

}  // namespace

std::expected<OsHandle, OsError> OsHandle::Open(
    const std::string& config_path) {
    os_handle* handle = nullptr;
    const os_status status = os_init(config_path.c_str(), &handle);
    if (status != OS_OK) {
        return std::unexpected(
            MakeOsError(status, "os_init(" + config_path + ")"));
    }
    return OsHandle(handle);
}

OsHandle::~OsHandle() {
    os_free(handle_);
}

OsHandle::OsHandle(OsHandle&& other) noexcept : handle_(other.handle_) {
    other.handle_ = nullptr;
}

OsHandle& OsHandle::operator=(OsHandle&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    os_free(handle_);
    handle_ = other.handle_;
    other.handle_ = nullptr;
    return *this;
}

std::expected<void, OsError> OsHandle::Subscribe(os_event_cb callback,
                                                 void* context) {
    return Check(os_event_subscribe(handle_, callback, context),
                 "os_event_subscribe");
}

std::expected<void, OsError> OsHandle::Start() {
    return Check(os_start(handle_), "os_start");
}

std::expected<WaitOutcome, OsError> OsHandle::Wait(uint32_t timeout_ms) {
    const os_status status = os_wait(handle_, timeout_ms);
    if (status == OS_TIMEOUT) {
        return WaitOutcome::kTimeout;
    }
    if (status == OS_OK || status == OS_STOPPED) {
        return WaitOutcome::kFinished;
    }
    return std::unexpected(MakeOsError(status, "os_wait"));
}

void OsHandle::Stop() {
    static_cast<void>(os_stop(handle_));
}

std::expected<void, OsError> OsHandle::Kill(uint32_t pid,
                                            uint64_t expected_start_time) {
    return Check(os_process_kill(handle_, pid, expected_start_time),
                 "os_process_kill(" + std::to_string(pid) + ")");
}

std::expected<void, OsError> OsHandle::MoveFile(const std::string& from,
                                                const std::string& to) {
    return Check(os_file_move(handle_, from.c_str(), to.c_str()),
                 "os_file_move(" + from + ")");
}

std::expected<void, OsError> OsHandle::DeleteFile(const std::string& path) {
    return Check(os_file_delete(handle_, path.c_str()),
                 "os_file_delete(" + path + ")");
}

std::expected<ProcessInfo, OsError> OsHandle::QueryProcess(uint32_t pid) {
    os_process_info raw{};
    const os_status status = os_process_get_info(handle_, pid, &raw);
    if (status != OS_OK) {
        return std::unexpected(MakeOsError(
            status, "os_process_get_info(" + std::to_string(pid) + ")"));
    }
    ProcessInfo info;
    info.pid = raw.pid;
    info.ppid = raw.ppid;
    info.image = raw.image;
    info.cmdline = raw.cmdline;
    info.user = raw.user;
    info.start_time = raw.start_time;
    return info;
}

}  // namespace nano_edr