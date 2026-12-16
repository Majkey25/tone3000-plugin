# Model download recovery

The loader checks the block's embedded model cache first. A local file uses
the existing stash lookup. Network reads run on the model loading pool.

## What happens after a failed transfer

For an interrupted HTTP 200 body or HTTP 408, 500, 502, 503 or 504, the
loader waits 250 ms and makes **one** new GET from byte zero. This also
handles empty bodies. It discards the first response before waiting, so a
changed model can never be assembled from two versions.

No connection, a `Retry-After` header, HTTP 401, 403, 429 and other
non-retryable responses go straight to the existing **Retry** button.
No range is requested, so a 206 partial response also fails. A model that
fails to prepare needs manual intervention. Signed-in manual retries use
the normal session refresh flow.

Both GETs share a 120-second budget, with at most 30 seconds requested for
each connection. The loader checks cancellation and elapsed time between
reads and during backoff. An operating system call already blocked in
connect or read can return later. Selecting another model, replacing the
tone or removing the block invalidates the old request. A late result
cannot replace a newer engine, mark it failed or update its cache.

## Integrity and persistence

The expected length must match the received bytes when available. With
unknown length or transparent decompression, the loader requires an
end-of-stream indication and checks the stream for errors. On backends
that report a broken connection as a normal EOF, these responses depend
on model preparation to catch malformed data.

Only a successfully prepared model enters the block cache. Ordinary project
and preset saves continue to embed referenced models. No partial files,
retry queue or additional catalog cache survive a restart. Each attempt
uses the current session's origin check. Transfer diagnostics report the
outcome, attempt count and final HTTP status without URLs or headers.

## Offline regression tests

Run `DspTests` with
`--gtest_filter=ModelDownloadTest.*:ModelUrlAuthTest.*:StateCacheTest.*`.
Scripted streams and a manual clock cover the transport. A temporary file
exercises the processor's failure, manual retry, save and reopen path.
