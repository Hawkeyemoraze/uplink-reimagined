# Screenshot baseline review log

Every baseline in this folder was looked at by a person (or by Claude, viewing the image) before it was accepted.
`tools/ci/screenshot-diff.sh --update --reviewed "<what you saw>"` appends a line per image: date | key | first 12 hex
digits of the PNG's sha256 | what was seen. CI (`tools/ci/check-baseline-review.sh`, in the Checks workflow) fails a pull
request that changes a baseline whose hash is not in this log. Baselines from before this log existed are unlisted and
count as unreviewed: re-baseline them with a review when a screen changes.
- 2026-12-07 | zephyr/zephyr-connection | 98b25136d371 | Viewed: Connection window solid glass with status, route, trace bar, red Disconnect; network map clear of link list; tutorial question opaque, no link text through
- 2026-12-07 | startscreen/network-over-links | d39646ef1082 | Viewed: Connection window solid glass with status, route, trace bar, red Disconnect; network map clear of link list; tutorial question opaque, no link text through
- 2026-12-07 | tutorial/tutorial-question | 11708fbc5188 | Viewed: Connection window solid glass with status, route, trace bar, red Disconnect; network map clear of link list; tutorial question opaque, no link text through
- 2026-12-07 | zephyr/zephyr-connection | 79e8af502b49 | Viewed: Connection window top right, solid glass, status, route, trace bar, red Disconnect; clear of the map centre
- 2026-12-07 | zephyr/zephyr-connection | fa06898e33ce | Viewed: narrower Connection window top right, solid glass, status, route, trace bar, red Disconnect; clear of the Gateway window
