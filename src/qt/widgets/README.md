# Qt Widgets frontend

This owner contains the concrete window, controls, documents, track bindings, layout and theme rendering. `wiola::qt_widgets` adapts portable application/presentation values and the QtCore projection service to widgets. Runtime pumping, persistence completion and decoder/device construction belong to their supplied owners.

The [widget tests](tests) exercise binding, selection, accessibility, painting, layouts and process journeys beside this frontend. Widget declarations should use the smallest complete types or forward declarations they require; implementation includes belong in the corresponding cpp when only a borrowed collaborator is declared. Source guides under each mechanism describe additional local lifetime rules.

SavedPlaylistManager presents an already accepted command outcome. Its binding guards widget lifetime after command completion, navigation changes and receipt observation. Closing the view during those callbacks preserves the command result and stops further presentation. An active changed observer retains its callable state until it returns, including when it closes the manager itself.

Theme acceptance owns its canonical palette and generation before publishing application palette events. Both palette delivery and theme-change observers may close the manager. The transaction guard checks QObject lifetime before releasing the busy state; reentrant theme requests remain busy while publication is active. Persistence and generation acceptance are complete before those public callbacks run.

`DocumentHost::register_views` owns discovery of its live document/browser views. `WindowPanels::install` owns central/dock/footer attachment, retention of omitted registered widgets and focus restoration. MainWindow coordinates layout preparation and persistence through these existing owners.

Artwork presentation checks original dimensions against its pixel budget before decoding.
JPEG receives the bounded thumbnail size when its codec advertises scaled decoding. Other
formats retain the existing owner-thread rendering path: Qt's scaled PNG reads measured
slower than that fallback, so a scaled-size capability is not treated as a speed guarantee. Original
size remains part of the cache entry so a later high-DPI inspector request can decode again
rather than enlarging an old thumbnail. Pixmaps and all widget notifications stay on the GUI
thread. The rendering benchmark measures cold/warm covers separately from fixture creation.

Track projection separates structural reconciliation from value replacement. Initial rows
move into an empty model in one insertion, clearing removes one range, and identity/order
preserving updates emit only value changes. These paths avoid temporary identity maps and
whole-row copies. Arbitrary sorting/filtering keeps the existing persistent-index remapping
contract; none of these paths resets the model. The projection benchmark records both
sort-affecting and value-only metadata batches without imposing machine-specific timing gates.

Artwork source state is addressed by canonical media identity; decoded images and pixmaps
are addressed by the existing stable content identity. Identical encoded album covers can
therefore share one decode and one size/DPI-specific pixmap across tracks. Placeholder
requests are still evaluated for each media source even when their rendered pixels are
shared. A content change updates only that source's latest identity, while other tracks can
keep using the old cover. Larger-DPI requests upgrade the shared decoded content; normal
byte/item budgets and LRU eviction still apply. The rendering benchmark includes twenty
tracks with identical cover content to expose accidental per-track decoding.
