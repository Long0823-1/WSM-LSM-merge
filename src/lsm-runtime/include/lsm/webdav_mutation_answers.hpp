#pragma once
// Parity item 259: WebDAV write
// mutations answered success
// without verifying the state
// landed. Linux PUT discarded the
// write and close results and
// wrote a short body as a complete
// file (truncating the old content
// first); Windows PUT judged the
// stream before close, so a close
// failure (delayed write, quota,
// network drive) still answered
// 201/204. Linux DELETE answered
// 204 when remove_all removed
// something even if children
// stayed, and 404 when everything
// failed but the target existed.
// MOVE/COPY on both OSes cleared
// the destination remove_all error
// unconditionally, so a directory
// COPY merged into leftovers
// behind a 204. Linux MKCOL used
// create_directories, silently
// creating missing parents where
// Windows (and WebDAV) answer 409.
// Both servers now decide through
// these shared verdicts; success
// statuses are unchanged, and only
// a success that was false becomes
// the existing failure status.

namespace lsm::runtime {

// A PUT persisted only when the
// whole body arrived and the
// stream is still good after
// close.
inline bool webdav_put_persisted(
    bool body_complete,
    bool stream_ok_after_close) {
    return body_complete &&
           stream_ok_after_close;
}

// DELETE: absent is 404, a removal
// that left the target (or failed)
// is 403 like Windows, gone is 204.
inline int webdav_delete_status(
    bool existed, bool remove_failed,
    bool still_exists) {
    if (!existed) return 404;
    if (remove_failed || still_exists)
        return 403;
    return 204;
}

// MOVE/COPY may proceed only when a
// pre-existing destination is
// actually gone, so nothing merges
// into leftovers.
inline bool webdav_overwrite_ready(
    bool dest_existed,
    bool dest_still_exists) {
    return !dest_existed ||
           !dest_still_exists;
}

// MKCOL: existing is 405, a missing
// parent is 409 (never create
// parents), created is 201, any
// other failure is 403.
inline int webdav_mkcol_status(
    bool exists, bool parent_is_dir,
    bool created) {
    if (exists) return 405;
    if (!parent_is_dir) return 409;
    return created ? 201 : 403;
}

}  // namespace lsm::runtime
