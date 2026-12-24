# Compound-heading null-font follow-up

A review found that26f2859 returned after filling the card band black if the
compound catalog/printed-ID heading had no fitting font. Its fallback handled an
existing but unreadable font, but skipped the null-font case.

`np_cl_paint` now treats null font, failed GDI metrics and line height below8px as
art-heading rejection. It releases any allocated font, disables art, rebuilds the
ordinary catalog-ID heading and retries ordinary font fitting. The existing text
path then draws all five labels. Only failure of that ordinary retry takes the
existing no-font exit. A valid readable compound heading still renders art.

`card-font-fallback` compiles the actual production painter body extracted verbatim
from `native/win32_cards.h`, with deterministic host-side GDI doubles. Its null
compound-font case permits the ordinary heading to succeed and asserts that the
ordinary fit is called, `[CL01]` is drawn, all five text labels are drawn, no art
region is drawn, and the DC/font lifecycle is balanced. Separate cases exercise
failed metrics,7px metrics, valid art, ordinary text without art, and failure of
both font fits. The doubles distinguish compound from ordinary by the actual
required heading string. They do not substitute a duplicate fallback implementation.

The same regression against the pinned26f2859 painter compiles and fails at the
intended missing-ordinary-fit assertion; the current painter passes. The focused suite passes5/5 and the MinGW
application compiles/links. This is a control-flow regression, not GDI rendering,
font readability or visual acceptance. No Windows GUI/allocation was used.

The26f2859 implementation and its source/evidence hash inventory remain pinned
historical records; their hashes describe that commit. The earlier95 final visual
evidence hashes remain unchanged. All original-art admitted cases still await
independent visual review and a separately authorized GUI run.
