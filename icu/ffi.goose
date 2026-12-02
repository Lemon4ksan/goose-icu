// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// C11 bridge extern declarations for shim/icu_bridge.c and shim/icu_format.c.
namespace icu;

extern fn native_is_available() -> i32 = "icu_bridge_is_available";
extern fn native_version(dst: u8[:], out_len: i64&) -> i32 = "icu_bridge_version";
extern fn native_default_locale(dst: u8[:], out_len: i64&) -> i32 = "icu_bridge_default_locale";
extern fn native_default_time_zone(
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_default_time_zone";
extern fn native_canonicalize_locale(
    tag:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_canonicalize_locale";
extern fn native_likely_subtags(
    tag:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_likely_subtags";
extern fn native_minimize_subtags(
    tag:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_minimize_subtags";
extern fn native_locale_part(
    tag:       const u8[:],
    part_kind: i32,
    dst:       u8[:],
    out_len:   i64&,
) -> i32 = "icu_bridge_locale_part";

extern fn native_collator_open(
    locale:             const u8[:],
    sensitivity:        i32,
    numeric:            i32,
    case_first:         i32,
    ignore_punctuation: i32,
    out_handle:         u32&,
) -> i32 = "icu_bridge_collator_open";
extern fn native_collator_close(handle: u32) = "icu_bridge_collator_close";
extern fn native_collator_compare(
    handle:  u32,
    a:       const u8[:],
    b:       const u8[:],
    out_cmp: i32&,
) -> i32 = "icu_bridge_collator_compare";

extern fn native_number_format_open(
    locale:                 const u8[:],
    style:                  i32,
    currency:               const u8[:],
    currency_display:       i32,
    notation:               i32,
    grouping:               i32,
    min_integer_digits:     i32,
    min_fraction_digits:    i32,
    max_fraction_digits:    i32,
    min_significant_digits: i32,
    max_significant_digits: i32,
    sign_display:           i32,
    out_handle:             u32&,
) -> i32 = "icu_bridge_number_format_open";
extern fn native_number_format_close(handle: u32) = "icu_bridge_number_format_close";
extern fn native_number_format_f64(
    handle:  u32,
    value:   f64,
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_number_format_f64";
extern fn native_number_format_i64(
    handle:  u32,
    value:   i64,
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_number_format_i64";

extern fn native_datetime_open(
    locale:              const u8[:],
    time_zone:           const u8[:],
    date_style:          i32,
    time_style:          i32,
    skeleton_or_pattern: const u8[:],
    is_raw_pattern:      i32,
    out_handle:          u32&,
) -> i32 = "icu_bridge_datetime_open";
extern fn native_datetime_close(handle: u32) = "icu_bridge_datetime_close";
extern fn native_datetime_format(
    handle:   u32,
    epoch_ms: f64,
    dst:      u8[:],
    out_len:  i64&,
) -> i32 = "icu_bridge_datetime_format";
extern fn native_time_zone_offset_ms(
    time_zone:     const u8[:],
    epoch_ms:      f64,
    out_offset_ms: i64&,
) -> i32 = "icu_bridge_time_zone_offset_ms";

extern fn native_plural_rules_open(
    locale:     const u8[:],
    is_ordinal: i32,
    out_handle: u32&,
) -> i32 = "icu_bridge_plural_rules_open";
extern fn native_plural_rules_close(handle: u32) = "icu_bridge_plural_rules_close";
extern fn native_plural_rules_select(
    handle:       u32,
    value:        f64,
    out_category: i32&,
) -> i32 = "icu_bridge_plural_rules_select";

extern fn native_relative_time_open(
    locale:       const u8[:],
    style:        i32,
    numeric_mode: i32,
    out_handle:   u32&,
) -> i32 = "icu_bridge_relative_time_open";
extern fn native_relative_time_close(handle: u32) = "icu_bridge_relative_time_close";
extern fn native_relative_time_format(
    handle:  u32,
    value:   f64,
    unit:    i32,
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_relative_time_format";

extern fn native_list_format_open(
    locale:     const u8[:],
    list_type:  i32,
    style:      i32,
    out_handle: u32&,
) -> i32 = "icu_bridge_list_format_open";
extern fn native_list_format_close(handle: u32) = "icu_bridge_list_format_close";
extern fn native_list_format_packed(
    handle:       u32,
    packed_items: const u8[:],
    item_lengths: const i64[:],
    dst:          u8[:],
    out_len:      i64&,
) -> i32 = "icu_bridge_list_format_packed";

extern fn native_display_names_open(
    locale:     const u8[:],
    style:      i32,
    out_handle: u32&,
) -> i32 = "icu_bridge_display_names_open";
extern fn native_display_names_close(handle: u32) = "icu_bridge_display_names_close";
extern fn native_display_names_of(
    handle:  u32,
    kind:    i32,
    code:    const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_display_names_of";

extern fn native_segmenter_open(
    locale:      const u8[:],
    granularity: i32,
    out_handle:  u32&,
) -> i32 = "icu_bridge_segmenter_open";
extern fn native_segmenter_close(handle: u32) = "icu_bridge_segmenter_close";
extern fn native_segmenter_set_text(
    handle: u32,
    text:   const u8[:],
) -> i32 = "icu_bridge_segmenter_set_text";
extern fn native_segmenter_next(
    handle:           u32,
    out_start:        i64&,
    out_end:          i64&,
    out_is_word_like: i32&,
    out_has_next:     i32&,
) -> i32 = "icu_bridge_segmenter_next";

extern fn native_normalize(
    form:    i32,
    src:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_normalize";
extern fn native_is_normalized(
    form:    i32,
    src:     const u8[:],
    out_res: i32&,
) -> i32 = "icu_bridge_is_normalized";
extern fn native_to_upper(
    locale:  const u8[:],
    src:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_to_upper";
extern fn native_to_lower(
    locale:  const u8[:],
    src:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_to_lower";
