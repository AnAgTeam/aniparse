# Source-native pagination

`GetFilters::from` is an optional `ListingPosition`. Absence starts a traversal.
The position is scoped to the operation, source/catalog/profile, query, and sort.
Changing any of those starts a new traversal. A client may persist the position,
but a source-owned cursor may expire; invalid continuations must not silently restart.

- `OffsetPosition{offset}` addresses a zero-based source element position.
- `PagePosition{number, page_size}` addresses a one-based source page. Convert to
  zero-based numbering only at the transport boundary when required by the API.
- `CursorPosition{token}` carries source-owned data, passed back unchanged.

Clients may construct offset/page addresses when the operation supports them.
An unsupported position kind, zero page number, or unsupported exact page size
is an argument error. Position types do not promise a stable snapshot or stable
identity at a position as the source changes.

`limit` is a positive size hint. At the beginning of a configurable-page traversal,
the source selects a supported size and includes it in `next`. A subsequent
explicit page size is exact: do not clamp it or replace it with a new hint.
The received row count may differ from this size. When `page_size` is absent,
the source owns page boundaries and the hint does not affect them. Never infer
a stride from the length of a response, and never derive a page from an offset.

`PageResults<T>::results` owns the returned values directly. Return the complete
fetched batch, without head/tail truncation to emulate an offset window. Clients
buffer unused rows. Local, already available collections can still expose direct
offsets; pagination must explicitly advance when they choose to return a subset.

`next` is the sole completion signal. A nonempty final batch may have no next.
If the source cannot determine completion in advance, return the following
position after a nonempty source response; a later empty source response ends it.
An empty *filtered* result may still have next. Advance using consumed server rows,
not the number of successfully mapped cards. Preserve explicit server continuation
metadata when available. `total_count` is optional and must not invent totals from
observed row counts or page counts.

`PaginationRequest.hpp` provides validation/resolution helpers and batch finishing
helpers. `source_page` accepts source-sized addresses; `sized_page` chooses a size
only for the initial request and validates exact later addresses. Neither slices
responses. Model-only code needs only `Pagination.hpp`.

For restoration, persist the query, ordering, identities, rows and continuation
consistently. A visible-item anchor is separate from the network position. An
application can restore cached rows even if the remote continuation is no longer
usable; resolving a new position around an anchor is source-dependent.
