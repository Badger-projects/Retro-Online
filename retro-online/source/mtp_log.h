// SPDX-License-Identifier: MIT
// Logging adapter for the MTP responder (adapted from ounce-mtp, MIT).
// The ounce-mtp sources call logPrintf()/logFsDiag(); here they are mapped to
// the app log (fsx::log_msg with an "mtp:" prefix).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void mtpLogf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void mtpLogDiag(const char* what, const char* path, const char* path2);

#ifdef __cplusplus
}
#endif

#define logPrintf mtpLogf
#define logFsDiag mtpLogDiag
