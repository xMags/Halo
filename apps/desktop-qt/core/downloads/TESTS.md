# Download tests: Rust to C++

Every test of the Tauri app's download engine (`src-tauri/src/downloads*`, removed from the repository)
and where its counterpart is here. "Not ported" always has a reason. All C++ tests
live in `apps/desktop-qt/tests/core/` and run with `scripts/check.ps1` or `scripts/check.sh`.

Programs: `tst_downloads_pure` (naming, rate, redirect, containment), `tst_download_engine`
(the engine against a local test source), `tst_download_segmented`, `tst_download_service`,
`tst_segment_plan`, `tst_segment_table`.

## naming.rs

| Rust | C++ |
| --- | --- |
| file_names_are_single_safe_components_with_known_extensions | tst_downloads_pure: fileNamesAreSingleSafeComponentsWithKnownExtensions |
| the_account_segment_separates_two_accounts_saving_one_source | theAccountSegmentSeparatesTwoAccountsSavingOneSource |
| a_video_id_stands_in_for_a_missing_release_name | aVideoIdStandsInForAMissingReleaseName |
| only_one_plain_component_is_a_safe_file_name | onlyOnePlainComponentIsASafeFileName |
| subtitle_languages_cannot_carry_path_separators | subtitleLanguagesCannotCarryPathSeparators |
| subtitle_extensions_ignore_queries_and_default_to_srt | subtitleExtensionsIgnoreQueriesAndDefaultToSrt |
| folder_names_are_safe_for_windows_and_read_like_the_title | folderNamesAreSafeForWindowsAndReadLikeTheTitle |

## rate.rs

| Rust | C++ |
| --- | --- |
| a_steady_transfer_reports_its_steady_rate | aSteadyTransferReportsItsSteadyRate |
| a_burst_is_averaged_over_the_window_rather_than_reported_raw | aBurstIsAveragedOverTheWindowRatherThanReportedRaw |
| old_samples_leave_the_window | oldSamplesLeaveTheWindow |
| going_backwards_restarts_the_measurement | goingBackwardsRestartsTheMeasurement |

## redirect.rs

| Rust | C++ |
| --- | --- |
| a_relative_location_stays_on_the_origin | aRelativeLocationStaysOnTheOrigin |
| another_host_or_port_is_a_new_origin | anotherHostOrPortIsANewOrigin |
| stepping_down_from_https_or_to_another_scheme_is_refused | steppingDownFromHttpsOrToAnotherSchemeIsRefused |
| the_hop_limit_and_malformed_locations_stop_the_chain | theHopLimitAndMalformedLocationsStopTheChain |

## containment.rs

| Rust | C++ |
| --- | --- |
| a_file_inside_a_root_is_contained | aFileInsideARootIsContained |
| a_sibling_that_shares_a_prefix_is_not_contained | aSiblingThatSharesAPrefixIsNotContained |
| climbing_out_with_parent_components_is_not_contained | climbingOutWithParentComponentsIsNotContained |
| relative_paths_and_relative_roots_never_match | relativePathsAndRelativeRootsNeverMatch |
| verbatim_and_plain_forms_of_one_drive_agree | verbatimAndPlainFormsOfOneDriveAgree |
| a_missing_file_inside_a_real_root_passes_the_resolved_check | aMissingFileInsideARealRootPassesTheResolvedCheck |

## segments.rs and segmented.rs

The planner, the budget, the table and the sidecar are ported with the Rust rules and
constants; the Rust tests of `segments.rs` map to `tst_segment_plan` and `tst_segment_table`
by name (a split shortens the busy segment, a retrying segment counts as taken, an unknown
size is never split, an unstarted segment is given back, progress is the sum, the sidecar
round trips, finished neighbours fold, a sidecar that no longer fits is refused, a part
without a sidecar is one finished segment, matching and different overlap bytes, the overlap
stops at the end of the file, the budget ramps and keeps its ceiling, retry delays, sidecar
paths). The 14 tests of `segmented.rs` drive the coordinator through fake bodies; here
the coordinator is driven through the real network stack against the local test source by
`tst_download_segmented` (several connections, one connection stays one, ranges ignored,
refusals retried, resume by piece, a table that no longer fits, remove deletes the table).
`everyConnectionIsItsOwnOnTheWire` has no Rust counterpart: one Qt network manager sends
its requests to a host down one HTTP/2 connection or at most six HTTP/1.1 ones, so each
connection goes out through a manager of its own.
Not ported: the Rust tests that inject a body that returns different bytes in the overlap
region mid-run, and the ones that time a stalled body inside one segment. The overlap
rule itself is tested in `tst_segment_table`.

## downloads.rs: the engine

| Rust | C++ (tst_download_engine unless noted) |
| --- | --- |
| a_pause_stops_a_request_still_waiting_for_its_answer | aPausedDownloadResumesByRangeAndIfRange (pause) and aSourceThatNeverAnswersIsRetriedThenGivesUp |
| a_source_that_never_answers_is_retried | aSourceThatNeverAnswersIsRetriedThenGivesUp |
| source_fingerprint_is_stable_and_url_free | tst_downloads_pure naming tests and aDownloadArrivesWholeAndItsRequestStaysOutOfTheIndex |
| rejects_non_http_sources | badRequestsAreRefusedBeforeAnythingIsWritten |
| content_range_is_parsed_and_impossible_ranges_are_refused | tst_downloads_pure: contentRangeIsParsedAndImpossibleRangesAreRefused |
| index_never_serializes_the_protected_source | aDownloadArrivesWholeAndItsRequestStaysOutOfTheIndex |
| an_index_written_before_replacements_existed_still_loads | not ported: the Qt index has never been written without `replaced_by`; the field is optional on read |
| caller_cannot_override_range_or_transport_headers | badRequestsAreRefusedBeforeAnythingIsWritten |
| subtitle_requests_need_a_short_language | badRequestsAreRefusedBeforeAnythingIsWritten |
| media_without_identity_is_refused | badRequestsAreRefusedBeforeAnythingIsWritten |
| job_ids_are_unique_and_do_not_expose_timestamps | not ported as a test: an id is a SHA-256 of the time, a counter and the source fingerprint, so a timestamp is never visible in it |
| missing_download_roots_keep_safe_index_records | aRecordPointingOutsideTheDownloadFolderIsNeverDeleted |
| relaunch_requeues_only_non_explicit_active_work | anInterruptedDownloadIsQueuedAgainAtLaunchAndFinishes, aPausedDownloadStaysPausedAcrossARestart |
| queue_is_account_scoped_and_oldest_first | downloadsRunOneAtATimeOldestFirst, aDownloadBelongsToItsAccount |
| backups_and_tombstones_are_neither_queued_nor_listed | aReplacementKeepsTheOldFileUntilTheNewOneIsWhole |
| http_failures_are_sanitized_by_retry_policy | aLinkThatNoLongerResolvesFailsAtOnceAndNeedsANewSource, aBusySourceIsRetriedAndThenGivesUp |
| a_missing_file_needs_a_new_source_but_a_network_failure_does_not | aLinkThatNoLongerResolvesFailsAtOnceAndNeedsANewSource |
| free_space_keeps_the_reserve_and_never_overflows | aDownloadThatCannotLeaveTheReserveFailsBeforeWritingAnything |
| roots_are_remembered_once_newest_first_and_capped | aChangedFolderTakesNewDownloadsAndTheOldOnesStayOpenAndDeletable (the cap is not ported) |
| file_names_skip_any_name_another_record_holds | covered by naming and the replacement tests (the next free name is taken) |
| a_title_folder_is_made_and_taken_away_again_when_a_start_fails | not ported as a test; the folder is removed when no free name is found (see below) |
| removing_a_download_takes_its_pictures_and_then_its_empty_title_folder | removingADownloadDeletesItsFilesAndItsFolder (no pictures: sidecars are not ported) |
| a_title_folder_with_something_else_in_it_is_kept | removingADownloadDeletesItsFilesAndItsFolder |
| a_title_folders_download_is_judged_by_its_root | aRecordPointingOutsideTheDownloadFolderIsNeverDeleted |
| a_file_with_the_titles_name_moves_the_download_to_the_next_free_name | askingAgainForTheSameSourceChangesNothingAndAnotherNeedsAReplacement |
| with_nested_roots_a_download_is_judged_by_the_root_it_was_saved_under | aChangedFolderTakesNewDownloadsAndTheOldOnesStayOpenAndDeletable |
| an_empty_title_folder_is_cleaned_up_under_a_download_folder_that_is_a_junction | not ported: junction handling is by `isContained`, tested with links in tst_downloads_pure (aLinkInsideARootIsNotContained) |
| deletion_outside_the_approved_roots_touches_nothing | aRecordPointingOutsideTheDownloadFolderIsNeverDeleted |
| an_interrupted_replacement_finishes_on_the_next_launch | aKeptFileWhoseReplacementVanishedComesBackAtLaunch |
| an_index_that_cannot_be_understood_is_set_aside_and_the_list_starts_empty | anIndexThatCannotBeUnderstoodIsSetAsideAndTheListStartsEmpty |
| a_missing_index_starts_empty_without_a_report | aMissingIndexStartsEmptyWithoutSettingAnythingAside |
| durable_json_writes_replace_existing_windows_files | aWriterCutOffMidWriteLeavesTheLastGoodIndex (the index goes through `QSaveFile`) |
| a_run_cleans_up_only_after_its_record_was_removed, a_run_never_cleans_up_files_another_record_names | removingADownloadDeletesItsFilesAndItsFolder, aRecordPointingOutsideTheDownloadFolderIsNeverDeleted |
| a_file_is_missing_only_when_its_folder_is_there_without_it | not ported: the Qt engine reports no "missing file" state of its own; `playableFile` is empty for a file that is gone |
| download_settings_are_read_set_aside_or_left_alone_at_launch | not ported: the folder choice is a `QSettings` value read once in `main.cpp` |

## Adoption at sign-in (`Adoption.cpp`, `tests/core/tst_adoption.cpp`)

Ported with Halo without an account, one for one: `adoption_moves_every_download_without_a_duplicate`,
`adoption_keeps_the_finished_copy_of_a_duplicate`, `adoption_discards_a_losing_downloads_backup_with_it`,
`adoption_never_deletes_a_copy_on_a_drive_it_cannot_reach`,
`a_finished_copy_on_a_drive_that_is_away_still_beats_an_unfinished_one`,
`a_re_download_in_progress_ranks_as_its_finished_backup`,
`a_copy_that_plays_now_beats_a_re_download_backed_by_a_finished_one` and
`adopting_into_the_same_partition_changes_nothing` keep their names in camel case. The Qt
engine has no "missing" state, so a finished record whose file is gone ranks as unfinished
(`aFinishedCopyWhoseFileIsGoneRanksAsUnfinished`), and
`signingInMovesTheDevicesDownloadsAndKeepsOneCopyOfADuplicate` (`tst_download_engine.cpp`)
runs it through the engine.

## Not ported on purpose (the Qt app starts with no Tauri data)

- `deleting_a_backup_spares_every_file_its_replacement_owns`
- relocation of existing files to a new default folder (`default_folder.rs`, `relocate.rs`)
- logo and art sidecars (`sidecar.rs`)

Changing the folder in Settings only moves where new downloads go; old ones stay where
they are and stay playable and deletable (tested).

## Gaps this mapping found

- Fixed with this mapping: an empty title folder no longer stays behind when `start` fails
  for want of a free file name (no test: 99 taken names are not worth staging); the
  Content-Range parser and the status classifier now have their own tests
  (`tst_downloads_pure`: contentRangeIsParsedAndImpossibleRangesAreRefused,
  statusesAreClassifiedForRetry).
- The cap on remembered former download folders is not ported.
