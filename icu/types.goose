// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Public types, error codes, ECMA-402 option structs, and opaque handles for
// goose-icu. All handles are backend-agnostic 32-bit generational identifiers.
namespace icu;

enum IcuError {
    Ok,
    Unavailable,
    InvalidArg,
    InvalidHandle,
    BufferTooSmall,
    LimitExceeded,
    Internal,
}

fn error_from_code(code: i32) -> IcuError {
    return match code {
        0 => IcuError.Ok,
        1 => IcuError.Unavailable,
        2 => IcuError.InvalidArg,
        3 => IcuError.InvalidHandle,
        4 => IcuError.BufferTooSmall,
        5 => IcuError.LimitExceeded,
        _ => IcuError.Internal,
    };
}

fn error_name(err: IcuError) -> const u8[:] {
    return match err {
        Ok => "Ok",
        Unavailable => "Unavailable",
        InvalidArg => "InvalidArg",
        InvalidHandle => "InvalidHandle",
        BufferTooSmall => "BufferTooSmall",
        LimitExceeded => "LimitExceeded",
        Internal => "Internal",
    };
}

// ---- Locale metadata -------------------------------------------------------

struct LocaleParts {
    language_buf: u8[16] = [0; 16],
    language_len: i64    = 0,
    script_buf:   u8[16] = [0; 16],
    script_len:   i64    = 0,
    region_buf:   u8[16] = [0; 16],
    region_len:   i64    = 0,
    variant_buf:  u8[32] = [0; 32],
    variant_len:  i64    = 0,
}

// ---- Collator types --------------------------------------------------------

enum CollatorSensitivity {
    Variant,
    Base,
    Accent,
    Case,
}

enum CaseFirst {
    None,
    Upper,
    Lower,
}

struct CollatorOptions {
    sensitivity:        CollatorSensitivity = CollatorSensitivity.Variant,
    numeric:            bool                = false,
    case_first:         CaseFirst           = CaseFirst.None,
    ignore_punctuation: bool                = false,
}

struct Collator {
    handle: u32 = 0,
}

// ---- NumberFormat types ----------------------------------------------------

enum NumberStyle {
    Decimal,
    Currency,
    Percent,
}

enum CurrencyDisplay {
    Symbol,
    NarrowSymbol,
    Code,
    Name,
}

enum NumberNotation {
    Standard,
    Scientific,
    Engineering,
    CompactShort,
    CompactLong,
}

enum NumberGrouping {
    Auto,
    Off,
    Always,
    Min2,
}

enum SignDisplay {
    Auto,
    Always,
    ExceptZero,
    Never,
    Accounting,
}

struct NumberFormatOptions {
    style:                  NumberStyle     = NumberStyle.Decimal,
    currency:               const u8[:]     = "",
    currency_display:       CurrencyDisplay = CurrencyDisplay.Symbol,
    notation:               NumberNotation  = NumberNotation.Standard,
    grouping:               NumberGrouping  = NumberGrouping.Auto,
    min_integer_digits:     i32             = -1,
    min_fraction_digits:    i32             = -1,
    max_fraction_digits:    i32             = -1,
    min_significant_digits: i32             = -1,
    max_significant_digits: i32             = -1,
    sign_display:           SignDisplay     = SignDisplay.Auto,
}

struct NumberFormat {
    handle: u32 = 0,
}

// ---- DateTimeFormat types --------------------------------------------------

enum DateTimeStyle {
    None,
    Full,
    Long,
    Medium,
    Short,
}

struct DateTimeFormatOptions {
    time_zone:  const u8[:]   = "",
    date_style: DateTimeStyle = DateTimeStyle.None,
    time_style: DateTimeStyle = DateTimeStyle.None,
    skeleton:   const u8[:]   = "",
    pattern:    const u8[:]   = "",
}

struct DateTimeFormat {
    handle: u32 = 0,
}

// ---- PluralRules types -----------------------------------------------------

enum PluralType {
    Cardinal,
    Ordinal,
}

enum PluralCategory {
    Zero,
    One,
    Two,
    Few,
    Many,
    Other,
}

fn plural_category_name(cat: PluralCategory) -> const u8[:] {
    return match cat {
        Zero => "zero",
        One => "one",
        Two => "two",
        Few => "few",
        Many => "many",
        Other => "other",
    };
}

struct PluralRules {
    handle: u32 = 0,
}

// ---- RelativeTimeFormat types ----------------------------------------------

enum RelativeTimeStyle {
    Long,
    Short,
    Narrow,
}

enum RelativeTimeNumeric {
    Always,
    Auto,
}

enum RelativeTimeUnit {
    Year,
    Quarter,
    Month,
    Week,
    Day,
    Hour,
    Minute,
    Second,
}

struct RelativeTimeOptions {
    style:   RelativeTimeStyle   = RelativeTimeStyle.Long,
    numeric: RelativeTimeNumeric = RelativeTimeNumeric.Always,
}

struct RelativeTimeFormat {
    handle: u32 = 0,
}

// ---- ListFormat & DisplayNames types ---------------------------------------

enum ListType {
    Conjunction,
    Disjunction,
    Unit,
}

enum ListStyle {
    Long,
    Short,
    Narrow,
}

struct ListFormatOptions {
    list_type: ListType  = ListType.Conjunction,
    style:     ListStyle = ListStyle.Long,
}

struct ListFormat {
    handle: u32 = 0,
}

enum DisplayNameKind {
    Language,
    Region,
    Script,
    Currency,
    Locale,
}

enum DisplayNameStyle {
    Long,
    Short,
    Narrow,
}

struct DisplayNames {
    handle: u32 = 0,
}

// ---- Segmenter & Normalization types ---------------------------------------

enum SegmenterGranularity {
    Grapheme,
    Word,
    Sentence,
}

struct Segment {
    start:        i64  = 0,
    end:          i64  = 0,
    is_word_like: bool = false,
}

struct Segmenter {
    handle: u32 = 0,
}

enum NormalizationForm {
    Nfc,
    Nfd,
    Nfkc,
    Nfkd,
}
