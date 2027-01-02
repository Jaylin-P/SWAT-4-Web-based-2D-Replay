# Changelog

[English](CHANGELOG.md) | [简体中文](CHANGELOG.zh-CN.md)

All notable changes to the **SWAT 4 Web-based 2D Tactical Replay System** are documented in this file.  
Official Chinese Community live update log: [https://swat4.cn/upd/replay](https://swat4.cn/upd/replay)

---

## [2027-01-02]

### Added
- Full end-to-end support for interactive map movers (`Engine.Mover`, covering electric sliding doors, double sliding doors, rolling gates, elevators/lifts, and moving bridges) across the map scanner, blueprint tool, server recorder, and web player—including real-time motion/open-close animation, travel track guides, operator attribution, event feed entries, and bilingual legend items.
- Added multiplayer CO-OP compliance shout and interactive goal tracking in the recorder, capturing server-side officer compliance shouts (`ServerIssueCompliance`) and native `Touch` events on VIP/item goals.
- Added legacy ballistic self-healing and bilingual door-lock (`door_lock`) labels in the web player, automatically trimming bogus `(0,0,0)` terminal hops and reclassifying wide-angle bent legacy trajectories previously mislabeled as penetration back to ricochets.
- Made the web player Mission Objectives panel (`#objHud`) collapsible and mobile-adaptive: clicking the header or pressing `Enter`/`Space` collapses it into a compact top-right pill that preserves live completion progress and the most urgent countdown/bomb timer, auto-collapses on mobile (`≤820px`) viewports on boot to keep the canvas unobstructed, and supports bounded independent scrolling plus bilingual toggle sync when expanded.

### Changed
- Upgraded the map scanner (`winmm.dll`) architecture and performance: added a 64×64 UU spatial tile index (`SpecialWalkIndex`) that applies non-zero-extent probes on demand only over `BlockingVolume`, `BlockingVolumePawnsOnly`, and shoot-through metal grating tiles (eliminating slow box sweeps across standard rooms/open terrain to match or exceed the fast baseline); embedded the same 3-entry chained `SmCycleGuard` corrupted-StaticMesh protection used by the recorder, upgraded with active-call-stack cycle detection and a scan-scoped O(1) exact back-edge cache `(mesh, parent -> child)` that preserves 100% of valid sibling geometry while dropping repeat bad-mesh queries to nanoseconds; enabled perpendicular pass-through seeding on closed electric doors/lifts and automatically filtered oversized non-door megastructure Movers larger than `600×600` UU.
- Deeply optimized recorder (`msimg32.dll`) hot paths and architecture: placed a 512-entry L1 `FName` dispatch cache ahead of `ProcessEvent` (auto-cleared on map loads/resets and guarded against VEH fault poisoning), switched doors and weapon ammo (`ClipBasedAmmo` / `RoundBasedAmmo`) to pure-memory fast paths, added per-tick readable-region caching and scratch container reuse, enforced monotonic event sorting across all write paths (with 16-round async write queue drained cleanly on exit), added session-lock quiescing for console shutdowns, added 10 MB log rotation, and synced the `>600×600` UU oversized non-door Mover filter with the scanner.
- Hardened proxy DLL (`msimg32.dll` / `winmm.dll`) ABI and fault isolation: switched real-module publication to atomic handles, matched exact 32-bit `__stdcall` fallback stack cleanup, eliminated `WaitForSingleObject` deadlocks under `DllMain` Loader Lock, unlocked per-thread held locks and restored the x87 FPU control word on VEH recovery, and increased bootstrap timeout to 60 seconds.
- Hardened Replay Hub and Uploader stability: changed uploader state pruning to evict only missing or expired entries (cap 50,000) to prevent repeated re-upload thrashing on multi-server hosts, added a 30-second socket timeout in `replay_hub`, and strictly rejected non-standard `NaN` / `Infinity` JSON payloads.

### Fixed
- Fixed the recorder misclassifying wide-angle wall and floor ricochets as orange bullet penetrations.
- Fixed solid-BSP embedded explosive props whose blocked rays caused the web player to draw an unoccluded full-room blast circle, creating a misleading visual impression of undamaged suspects inside the blast radius.
- Fixed multiple combat and gadget inaccuracies in the recorder: FRTE enemy hand grenades misreported as grenade launchers, PVP lightstick glow lifetime double-multiplied, instant-detonating RPG/suicide vests missed, Pepper Spray cone/pitch offsets, point-blank Pepper-Ball early-cloud queue desync, overly strict close-range multi-pellet shotgun parallax tolerance, Taser probes and `TraceFire` capture timing & high-tickrate duplicate fire events, big/small lean fire origins (`LeanState` / `int32 LWSrollrate`), and AI shooter aim height and live `CurrentWeaponTarget` dual-axis aim angles.
- Fixed door, mission, and interaction edge cases in the recorder: `OpeningBlocked` door rattle misreported as opening, FR/FRTE pre-broken interactive doors skipped, missing bomb defuser attribution, stale briefcase flags (with stationary drop delta frames) and same-tick drop-to-pickup loss, missing Smash & Grab goal completion detection and post-round tail goal false triggers, same-tick shared `Reaction_DamageRadius` phantom blasts and missing instigator attribution, suppressed arrested-unit taunts leaking through timer polling, premature round-number increments on quick round resets, and broken same-map Single-Player restart detection.
- Fixed ROE and faction isolation edge cases in the recorder: non-incapacitating melee and plain damage falsely raising unauthorized use of force, `SwatZombie` and friendly NPCs mistakenly counted in suspect ROE/surrender/revolt or treated as Entry Team SWAT triggering friendly-fire ROE, FRTE misclassifying injured teammates as hostage injuries (`hj`), and suspect gunshot/melee hostage injuries misattributed to SWAT.
- Fixed web player v2 normalization dropping the door `keep_wedge` flag and friendly NPC `squad="ally"` assignment (including trails), inverted first-half elevator direction arrows, electric-door gas occlusion anchor & relative-floor wall-pocket ghosting, narrow-mobile `#objHud` vs `#floorBar`/`#unitInspector` overlap, and height offsets for select evidence, door, briefcase-goal, and floor events that caused occasional multi-story misassignment.
- Fixed the map scanner emitting center-origin `SingleDoor.DoorModel` records that made single doors look shortened and carved gaps out of adjacent solid walls, and added backward-compatible closed-door wall protection in the web player for already-scanned blueprints.
- Fixed non-zero-extent scanner probes grazing regular BSP wall seams and roof parapets, sideways door/mover wall-cavity seeding and deep auxiliary seed snapping leaking into under-map voids or high rooftops, and `WM_PAINT` re-entry crashes (`UGUIVertList::Draw`) when alt-tabbing during long scans.
- Fixed recorder path resolution when the working directory is under `%SystemRoot%`, `ServerTag` sanitization collisions when too short, JSON emitting `-0.0` or non-finite floats, and insufficient bounds checks when reading `FString` properties.
---

## [2026-12-31]

### Added
- Added 3-invariant ILT thunk self-validation and bidirectional chained coexistence with `winmm.dll` (`Swat4MapScan`), preventing custom-map corrupted StaticMesh collision trees from causing `0xC00000FD` stack overflows or out-of-bounds node crashes during player/AI movement sweeps and point checks.

### Changed
- Expanded the recorder's `SmCycleGuard` corrupted-StaticMesh protection to cover all 3 independent recursive collision-tree entry points in `Engine.dll` (zero-extent ray `LineCheck`, non-zero-extent box-sweep `LineCheck`, and `PointCheck`), raising per-query recursion depth and node-visit caps to `256` / `8192` with independent per-slot counters.
- Added a fixed `5.0`-second multiplayer post-end tail buffer in the recorder: when a multiplayer round enters post-mission wrap-up (`bAlreadyEnded=1` while still in `MidGame` with `NetRoundInProgress=1`), recording continues for `5.0` seconds to capture the deciding shot, mid-air grenade detonations, and aftermath, while immediately finalizing early on `PostGame`, map change, quick round reset, all players leaving, or round restart; Single-Player Career stays at `0`-second immediate finalize after sampling the final tick.

### Fixed
- Fixed modded instant-fail CO-OP servers (as well as PVP deciding kills/VIP/bomb ends and Single-Player Career) triggering round-end on the same tick causing the recorder (including mid-tick `ProcessEvent` round-end hooks) to close the archive before sampling units/weapons/deaths, swallowing the fatal shot and death frame.
- Fixed `GRI.RoundTime` jumping (e.g., `0 → 30`) upon entering `GAMESTATE_PostGame` countdown spuriously triggering `round_timer_reset` to bypass final-tick sampling or prematurely unlock `mpPostRoundBlock`, and ensured `ShutdownRecorderHooks` and Single-Player `SwatGamePlayerController.Destroyed` flush `round_end` cleanly when interrupting an ending round.

---

## [2026-12-30]

### Fixed
- Fixed wedged doors losing their wedge icon prematurely in the web player after a breaching shotgun breaks only the lock (`lock_only`, door remains closed and wedged in SEF / FR / FRTE).
- Fixed wedged doors aborted in `BeingBlasted` by breaching shotguns or battering rams retaining stale `PendingPosition` / `DesiredPosition` / `MR_Blasted` state that triggered a phantom "Breached Door" and subsequent "Closed Door" the instant the wedge was removed (and cleared stale non-C2 pending breach cache so rapid unwedge + normal manual open within 600ms is not misclassified as a breach).
- Fixed C2 detonations on already-broken wedged doors in FRTE being blocked by the `!curWedged` gate into a split `c2_reblast` + plain `door_open` or tick+1 close/open flicker, and stopped hardcoding `curWedged = false` on `RemoveDoorFromFrame()` door detachment so residual doorframe wedges stay synced via `keep_wedge`.
- Fixed C2 (and Vanilla 1.1 / TSS breaching shotguns) destroying a wedge during a breach emitting a duplicate misleading "Removed Wedge" (`door_unwedge`) event on the same tick.
- Fixed non-C2 breaches (breaching shotguns or battering rams) on a door carrying an undetonated C2 charge clearing the planted C2 icon in the web player or misattributing the breach / door-trap disable as a C2 blast in the recorder, and cleared `pendingDoorBreach` on open-door `c2_reblast` so closing the door within 600ms cannot bounce back open.

---

## [2026-12-28]

### Changed
- Refactored the recorder plugin's `ProcessEvent` hot path into an ultra-thin trampoline plus on-demand post-snapshot slow paths, cutting routine recursive stack frame overhead by over 90% and eliminating idle string/memory construction overhead on high-frequency engine traffic.
- Hardened level-teardown flush timing in the recorder: monitors `LevelInfo.bLevelChange` on every tick before the `ULevel::Tick` sample gate and synchronously hooks actual map-teardown entry points (`PreLevelChange` / `PreLevelChangeCleanup` / `ProcessServerTravel` without truncating travel countdown tails), flushing rounds early and suppressing teardown actor-destruction noise while preserving Single-Player mission restart handling.
- Hardened the recorder's VEH hardware-fault recovery guard: restores the x86 `FS:[0]` SEH chain head and Direction Flag (`cld`) on recovery, adds a stack-pointer bounds check to prevent jumping into a dead unwound frame after unhandled SEH exceptions, and resets StaticMesh and interaction capture depth counters.

### Fixed
- Fixed dead CO-OP Red Team players triggering spurious "Switched Team" notifications and oscillating between Red and Blue squad groups.
- Fixed dead CO-OP squad leaders not staying synced with the engine's authoritative `PRI.IsLeader` state, and fixed Single-Player `Lead` losing the squad leader badge on tick 2.
- Fixed mid-round Red Team joins occasionally emitting a false "Blue → Red" squad switch when `PRI` attaches one tick late, and fixed Vanilla 1.1 CO-OP players being erroneously labeled Blue upon death.
- Fixed potential desync between squad state and `team_switch` events when a CO-OP player rapidly toggles Blue/Red within 600ms.
- Fixed CO-OP respawn mods missing same-tick squad-switch-on-respawn events, and fixed dead CO-OP Suspect human players being falsely detached as stale due to non-authoritative fallback team numbers.
- Fixed FRTE free-look (`bShoulderLook`) displaying incorrect body orientation when the recorder fabricated a body-yaw lock in scenarios where body and view yaw were not decoupled.
- Fixed door-mounted frag traps losing their BSP zone (`Region.ZoneNumber`) upon immediate post-detonation destruction, causing blast coverage to be erroneously clipped into a tiny invisible sliver.
- Fixed aiming during big lean (`LeanState`) swinging the leaned-out body icon around the foot anchor instead of keeping the lean axis locked on `LeanLockedYaw` and rotating only the vision cone in place (with full compatibility for simultaneous big lean + free-look, AI cover leans, and legacy replays).
- Fixed consecutive team switches dropping subsequent switch events (such as PVP dead-wait back-and-forth switches or rapid CO-OP Blue/Red toggles) and leaving the "Switched" sidebar badge active after returning to the original team.
- Fixed big-lean visual offset being shorter than the engine's `LeanHorizontalDistance` (`44 UU`) and units killed or incapacitated while leaning snapping back behind cover on the death frame instead of remaining at their leaned-out fall position until respawn/revival.

---

## [2026-12-27]

### Changed
- Refactored the recorder plugin's reflection cache and hot paths (single-pass per-class property/function indexing, VEH-guarded short-lived memory page cache, single-pass target pre-filtering, and per-class ammo name caching), eliminating round-start cold-cache stalls and reducing routine recording overhead on high-tickrate servers.
- Upgraded floor slicing and assignment in both the web player and Blueprint QA Inspector: added a switchback-stairwell mid-landing plateau-avoiding split algorithm, calibrated precise per-entity UE2 ground height offsets, and added spatial floor-grid verification to prevent empty-layer misassignment.
- Upgraded end-to-end actor tracking in the recorder to a dual `pointer + FName index` identity check, systematically eliminating object ID collisions caused by UE2 32-bit heap address reuse.
- Refined labels across select interaction progress rings, tactical event feed entries, and legend items.

### Fixed
- Fixed multi-story floor misalignment between map floorplans and pawns, doors, evidence, throwable trajectories, explosions, and interaction events.
- Fixed server main-thread hitches and early-round ping spikes caused by heavy memory validation bursts during round-start cold-cache initialization.
- Fixed invalid memory access crashes triggered after clearing reflection caches on round initialization.
- Fixed invalid memory access and false circuit-breaker trips during map unload and level transition windows.
- Fixed UE2 heap address reuse causing ID mix-ups across evidence tracking (including suspect reclaim-and-redrop), throwables and Pepper-Balls, 40mm HE/RPG classification, weapons and active progress-bar tools, door traps, impact caches, EMT evacuations, and ROE victim attribution.
- Fixed expired parked AI stun goals being misreported as continuously stunned while preempted by actions such as cuffing (while faithfully preserving engine-restarted stuns after preemption, keeping the original non-lethal stun subtype without emitting duplicate hit events).
- Fixed dead, incapacitated, or EMT-evacuated units permanently retaining residual Flash/Stinger stun rings.
- Fixed door wedge placement/removal, toolkit lockpicking, C2 placement/disarm, and door trap trigger/disarm events showing empty actors or misattributing actions to suspects/arrested units when the engine did not refresh `LastInteractor` (while preserving valid attribution when suspects unlock doors from inside or use door tools in PVP).
- Fixed door-mounted frag traps and similar booby traps drawing blast coverage through closed door leaves when detonating on the opening frame due to forcibly skipping the door collision body.
- Fixed multi-story switchback-stairwell mid-landings near the 50% story midpoint being split across floors, creating floating floor fragments and brief floor-assignment bounce as units cross the landing.
- Fixed dropped evidence visibly teleporting to the collecting officer's feet at the moment of collection due to appending a collection-time path jump during physics desync.
- Fixed FRTE incremental push/pull door opening events missing actor attribution when `SwatDoor.LastInteractor` was not refreshed.
- Fixed dropped weapons destroyed via fell-out-of-world being misclassified as suspect weapon reclaims, and fixed the `SwatEnemy::PickUpWeaponModel` hook being short-circuited by an early-return filter.

---

## [2026-12-26]

### Added
- Smart auto-follow state machine for the Tactical Event Feed: automatically tracks the latest active event during playback, suspends auto-tracking on manual scrolling (automatically resuming 10 seconds after scrolling stops), allows free unrestricted browsing while paused, and immediately snaps back to the current timeline event when playback resumes.

### Changed
- Improved web player taser visual effects: draws perpendicular zigzag electric arcs with distance-adaptive segment counts, plus an electric impact spark ring at the exact hit point and cross-floor arrow indicators.
- Refactored the desktop and mobile layout of the "Units & Status" and "Tactical Event Feed" panels for better visibility and interaction (balanced 50/50 resizable desktop split and mobile tabbed bottom drawer for normal and fullscreen views).
- Added and refined legend items (split Suspect Surrendered and Hostage Compliant icons, plus taser impact spark icon).

### Fixed
- Re-audited and corrected recorder-side weapon attribute matching rules, fixing issues where certain weapons did not reflect their true in-game range and properties.

---

## [2026-12-25]

### Added
- Mid-air explosion multi-floor impact layer detection with cross-floor stacked indicator arrows.
- Real-time dropped evidence trajectory tracking.
- Dynamic CO-OP Red/Blue squad and Squad Leader (`★`) display, supporting live cross-squad card migration, synchronized squad headers and counts, and automatic leader pinning.
- PVP team group headers with seamless camera follow-lock and unit inspector handoff.
- Enhanced penetration follow-through and multi-pellet ray matching, preserving all raw impact points, all penetration/ricochet vertices, and 3D muzzle aim direction & range.
- Boolean direct-hit detection for Triple-Baton and all grenade launchers, plus high-speed ballistic tracking on polled fire paths so all 3 bouncing split projectiles of Triple-Baton rounds are tracked end-to-end.
- Event tracking for suspect/hostage kneeling surrender/compliance and suspect stand-up revolt, automatically distinguishing fake surrender (drawing a concealed sidearm) from standing up to reclaim a dropped weapon.
- Visual kneeling surrender badge on the 2D map.
- Dynamic map callout, tactical event feed, and timeline markers for suspect stand-up revolt and fake surrender.

### Changed
- Tuned explosive blast radius expansion animation speed.
- Refactored sidebar unit card layout to eliminate height jitter.
- Automatically close the Match List drawer when clicking (desktop) or tapping (mobile) the map canvas.

### Fixed
- Calibrated throwable explosion blast occlusion geometry.
- Fixed player team/squad switch notification callouts.
- Fixed 40mm grenade launcher detonations being mislabeled as fragmentation grenades.
- Fixed dropped weapon evidence position offset and missing collector attribution.
- Fixed duplicate same-name cards appearing after a PVP team switch and respawn.
- Fixed Beanbag shotgun penetration hits being misclassified as generic Stinger/stun instead of Beanbag stun.
- Fixed Pepper-Ball penetration hits being misclassified as CS Gas instead of Pepper-Ball stun.
- Fixed occasional missed recording of non-lethal shots.
- Fixed empty shooter and default weapon name being recorded when hitting an already-stunned target with follow-up shots.
- Fixed Pepper Spray hits occasionally bypassing engine attribution and losing the true shooter and weapon name.
- Fixed melee bash strikes occasionally being misclassified as Stinger/stun instead of melee strike.
- Fixed suspects standing up to reclaim their own dropped weapon causing that evidence item to be wrongly marked as destroyed or collected.

---

## [2026-12-24]

### Fixed
- Fixed backend health-monitoring uploader instances overwriting each other due to missing port, path, and host isolation.
- Fixed stale renamed instances or frozen server processes failing to trigger health-monitor alerts.
- Resolved potential blocking and hot-path performance issues in the server replay recorder plugin (`msimg32.dll`).

---

## [2026-12-23]

### Added
- Display a "Switched Team" callout on the map and in the tactical event feed when a PVP player switches sides mid-round.
- Dimmed styling and switched-team badge for a player's previous team entry in the sidebar.
- Live server join/leave detection synchronized across the sidebar roster, 2D map, and tactical event feed.
- Dedicated dynamic Spectator group with state transitions, bidirectional timeline sync, spectator feed events, and legend icon.

### Changed
- Stopped auto-loading and auto-playing a demo on page open; the player now waits for user selection or local file import.
- Grouped matches in the Match List by live game server hostname (`ServerName`).
- Refined replay viewer UI layout.
- Closing the unit inspector card no longer automatically releases camera follow-lock.
- Removed the persistent top follow-lock banner; an unlock prompt now appears automatically when attempting to pan the locked viewport.
- Mobile display and touch UX overhaul: removed fixed-height squishing, added sticky bottom playback controls, single-row horizontally scrollable top toolbar with high-frequency buttons up front, full touch gestures (single-finger pan, pinch-to-zoom, tap to select/dismiss unit card, double-tap to reset view), and HUD overlap/overflow prevention.

### Fixed
- Fixed abnormal round endings re-recording deceased bodies of disconnected players into the next round.
- Fixed the timeline scrub bar being obscured and unclickable in Theater Fullscreen mode.
- Fixed surviving player pawns not immediately destroyed during post-round scoreboard screens causing ghost AFK recordings.
- Fixed UE2 heap pointer reuse collisions and cross-team overwrites causing incorrect team sync and duplicate-unit spam in the same frame.
- Fixed same-team duplicate player names swallowing corpses or terminating recording prematurely.
- Fixed cross-team duplicate player names falsely triggering "Switched Team" events.
- Fixed unit registration index conflicts and added support for mid-round `/name` renames.
- Fixed evidence items remaining stuck at their original pre-drop position after a suspect moved and died.
- Fixed Battering Ram breaches not showing breach events or visual effects.
- Improved `scanner-dll` to fix missing walkable areas on maps with bullet-penetrable metal grating terrain.
- Fixed duplicate explosion detection for thrown gadgets.
- Fixed SEF-family empty tactical slot placeholders and pre-spawned unowned multiplayer objects displaying nonexistent equipment in the player roster.

---

## [2026-12-22] — Initial Public Beta

- Launched the SWAT 4 Web-based 2D Tactical Replay System for public beta testing.
