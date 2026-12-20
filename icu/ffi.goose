// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// C11 bridge extern declarations for shim/icu_bridge.c and shim/icu_format.c.
namespace icu;

import .types;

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
extern fn native_locale_to_language_tag(
    tag:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_locale_to_language_tag";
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
extern fn native_locale_get_keyword(
    locale:  const u8[:],
    key:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_locale_get_keyword";
extern fn native_locale_set_keyword(
    locale:  const u8[:],
    key:     const u8[:],
    val:     const u8[:],
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_locale_set_keyword";

extern fn native_supported_calendars(
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_supported_calendars";
extern fn native_supported_collations(
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_supported_collations";
extern fn native_supported_currencies(
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_supported_currencies";
extern fn native_supported_numbering_systems(
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_supported_numbering_systems";
extern fn native_supported_time_zones(
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_supported_time_zones";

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

// Invariant(file:shim/icu_format.c#L769): 21-param C ABI must match icu_bridge_number_format_open_v3 argument order.
// Cost: mismatched field order or types corrupts number skeletons and handles.
extern fn native_number_format_open_v3(
    locale:                 const u8[:],
    style:                  i32,
    currency:               const u8[:],
    currency_display:       i32,
    currency_sign:          i32,
    unit:                   const u8[:],
    unit_display:           i32,
    notation:               i32,
    compact_display:        i32,
    grouping:               i32,
    min_integer_digits:     i32,
    min_fraction_digits:    i32,
    max_fraction_digits:    i32,
    min_significant_digits: i32,
    max_significant_digits: i32,
    sign_display:           i32,
    rounding_mode:          i32,
    rounding_increment:     i32,
    trailing_zero_display:  i32,
    numbering_system:       const u8[:],
    out_handle:             u32&,
) -> i32 = "icu_bridge_number_format_open_v3";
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
extern fn native_number_format_decimal(
    handle:        u32,
    ascii_decimal: const u8[:],
    dst:           u8[:],
    out_len:       i64&,
) -> i32 = "icu_bridge_number_format_decimal";
extern fn native_number_format_to_parts(
    handle:        u32,
    value:         f64,
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_number_format_to_parts";
extern fn native_number_format_decimal_to_parts(
    handle:        u32,
    ascii_decimal: const u8[:],
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_number_format_decimal_to_parts";
extern fn native_number_format_range(
    handle:  u32,
    start:   f64,
    end:     f64,
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_number_format_range";
extern fn native_number_format_range_to_parts(
    handle:        u32,
    start:         f64,
    end:           f64,
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_number_format_range_to_parts";
extern fn native_number_format_decimal_range(
    handle:    u32,
    start_dec: const u8[:],
    end_dec:   const u8[:],
    dst:       u8[:],
    out_len:   i64&,
) -> i32 = "icu_bridge_number_format_decimal_range";
extern fn native_number_format_decimal_range_to_parts(
    handle:        u32,
    start_dec:     const u8[:],
    end_dec:       const u8[:],
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_number_format_decimal_range_to_parts";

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
extern fn native_datetime_format_to_parts(
    handle:        u32,
    epoch_ms:      f64,
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_datetime_format_to_parts";
extern fn native_datetime_format_range(
    handle:   u32,
    start_ms: f64,
    end_ms:   f64,
    dst:      u8[:],
    out_len:  i64&,
) -> i32 = "icu_bridge_datetime_format_range";
extern fn native_datetime_format_range_to_parts(
    handle:        u32,
    start_ms:      f64,
    end_ms:        f64,
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_datetime_format_range_to_parts";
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
extern fn native_plural_rules_categories(
    handle:  u32,
    dst:     u8[:],
    out_len: i64&,
) -> i32 = "icu_bridge_plural_rules_categories";
extern fn native_plural_rules_select_formatted(
    pr_handle:    u32,
    nf_handle:    u32,
    value:        f64,
    out_category: i32&,
) -> i32 = "icu_bridge_plural_rules_select_formatted";
extern fn native_plural_rules_select_formatted_decimal(
    pr_handle:     u32,
    nf_handle:     u32,
    ascii_decimal: const u8[:],
    out_category:  i32&,
) -> i32 = "icu_bridge_plural_rules_select_formatted_decimal";
extern fn native_plural_rules_select_range(
    pr_handle:    u32,
    nf_handle:    u32,
    start:        f64,
    end:          f64,
    out_category: i32&,
) -> i32 = "icu_bridge_plural_rules_select_range";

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
extern fn native_relative_time_format_to_parts(
    handle:        u32,
    value:         f64,
    unit:          i32,
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_relative_time_format_to_parts";

extern fn native_list_format_open(
    locale:     const u8[:],
    list_type:  i32,
    style:      i32,
    out_handle: u32&,
) -> i32 = "icu_bridge_list_format_open";
extern fn native_list_format_close(handle: u32) = "icu_bridge_list_format_close";
// Defense(abi-bounds): C bridge verifies packed length sums and enforces ICU_MAX_LIST_ITEMS (1024).
// Cost: negative or overflowing lengths cause out-of-bounds reads during UTF-16 unpacking.
extern fn native_list_format_packed(
    handle:       u32,
    packed_items: const u8[:],
    item_lengths: const i64[:],
    dst:          u8[:],
    out_len:      i64&,
) -> i32 = "icu_bridge_list_format_packed";
extern fn native_list_format_packed_to_parts(
    handle:        u32,
    packed_items:  const u8[:],
    item_lengths:  const i64[:],
    dst:           u8[:],
    out_text_len:  i64&,
    parts:         FormatPart[:],
    out_parts_len: i64&,
) -> i32 = "icu_bridge_list_format_packed_to_parts";

extern fn native_display_names_open(
    locale:     const u8[:],
    style:      i32,
    out_handle: u32&,
) -> i32 = "icu_bridge_display_names_open";
extern fn native_display_names_open_ext(
    locale:           const u8[:],
    style:            i32,
    language_display: i32,
    fallback_none:    i32,
    out_handle:       u32&,
) -> i32 = "icu_bridge_display_names_open_ext";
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

extern fn native_regexp_prop_lookup(
    expr:          const u8[:],
    allow_strings: i32,
    out_kind:      u8&,
    out_val:       u32&,
) -> i32 = "icu_bridge_regexp_prop_lookup";
extern fn native_regexp_prop_match(
    kind:        u8,
    val:         u32,
    cp:          u32,
    match_flags: u8,
) -> i32 = "icu_bridge_regexp_prop_match";
extern fn native_regexp_str_prop_contains(
    sp_id:    u32,
    utf8_str: const u8[:],
    icase:    i32,
) -> i32 = "icu_bridge_regexp_str_prop_contains";
// Invariant(file:shim/icu_bridge.c#L2789): return bitmask sets bit k for each matching length k in 1..16 code points.
// Cost: misinterpreting bit offsets breaks ECMA-262 RegExp /v string property matching.
extern fn native_regexp_str_prop_lengths(
    sp_id:    u32,
    input:    const u8[:],
    pos:      i64,
    backward: i32,
    icase:    i32,
) -> u32 = "icu_bridge_regexp_str_prop_lengths";
extern fn native_fold_case(cp: u32) -> u32 = "icu_bridge_fold_case";
extern fn native_is_id_start(cp: u32) -> i32 = "icu_bridge_is_id_start";
extern fn native_is_id_continue(cp: u32) -> i32 = "icu_bridge_is_id_continue";
