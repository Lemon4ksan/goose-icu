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

// ---- FormatPart (shared by formatToParts & formatRangeToParts) -------------

const PART_LITERAL:            u8 = 0;
const PART_INTEGER:            u8 = 1;
const PART_FRACTION:           u8 = 2;
const PART_DECIMAL:            u8 = 3;
const PART_GROUP:              u8 = 4;
const PART_PLUS_SIGN:          u8 = 5;
const PART_MINUS_SIGN:         u8 = 6;
const PART_PERCENT_SIGN:       u8 = 7;
const PART_CURRENCY:           u8 = 8;
const PART_EXPONENT_SEPARATOR: u8 = 9;
const PART_EXPONENT_MINUS:     u8 = 10;
const PART_EXPONENT_INTEGER:   u8 = 11;
const PART_COMPACT:            u8 = 12;
const PART_UNIT:               u8 = 13;
const PART_NAN:                u8 = 14;
const PART_INFINITY:           u8 = 15;
const PART_APPROXIMATELY_SIGN: u8 = 16;
const PART_ERA:                u8 = 20;
const PART_YEAR:               u8 = 21;
const PART_MONTH:              u8 = 22;
const PART_DAY:                u8 = 23;
const PART_WEEKDAY:            u8 = 24;
const PART_DAY_PERIOD:         u8 = 25;
const PART_HOUR:               u8 = 26;
const PART_MINUTE:             u8 = 27;
const PART_SECOND:             u8 = 28;
const PART_FRACTIONAL_SECOND:  u8 = 29;
const PART_TIME_ZONE_NAME:     u8 = 30;
const PART_RELATED_YEAR:       u8 = 31;
const PART_YEAR_NAME:          u8 = 32;
const PART_ELEMENT:            u8 = 40;

const PART_SOURCE_SHARED: u8 = 0;
const PART_SOURCE_START:  u8 = 1;
const PART_SOURCE_END:    u8 = 2;

struct FormatPart {
    kind:     u8  = 0,
    source:   u8  = 0,
    reserved: u16 = 0,
    start:    u32 = 0,
    end:      u32 = 0,
}

fn format_part_name(kind: u8) -> const u8[:] {
    return match kind {
        1 => "integer",
        2 => "fraction",
        3 => "decimal",
        4 => "group",
        5 => "plusSign",
        6 => "minusSign",
        7 => "percentSign",
        8 => "currency",
        9 => "exponentSeparator",
        10 => "exponentMinusSign",
        11 => "exponentInteger",
        12 => "compact",
        13 => "unit",
        14 => "nan",
        15 => "infinity",
        16 => "approximatelySign",
        20 => "era",
        21 => "year",
        22 => "month",
        23 => "day",
        24 => "weekday",
        25 => "dayPeriod",
        26 => "hour",
        27 => "minute",
        28 => "second",
        29 => "fractionalSecond",
        30 => "timeZoneName",
        31 => "relatedYear",
        32 => "yearName",
        40 => "element",
        _ => "literal",
    };
}

fn format_part_source_name(source: u8) -> const u8[:] {
    return match source {
        1 => "startRange",
        2 => "endRange",
        _ => "shared",
    };
}

// ---- NumberFormat types ----------------------------------------------------

enum NumberStyle {
    Decimal,
    Currency,
    Percent,
    Unit,
}

enum CurrencyDisplay {
    Symbol,
    NarrowSymbol,
    Code,
    Name,
}

enum CurrencySign {
    Standard,
    Accounting,
}

enum UnitDisplay {
    Short,
    Long,
    Narrow,
}

enum NumberNotation {
    Standard,
    Scientific,
    Engineering,
    CompactShort,
    CompactLong,
}

enum CompactDisplay {
    Short,
    Long,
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
    Negative,
}

enum RoundingMode {
    HalfExpand,
    Ceil,
    Floor,
    Expand,
    Trunc,
    HalfCeil,
    HalfFloor,
    HalfTrunc,
    HalfEven,
}

enum TrailingZeroDisplay {
    Auto,
    StripIfInteger,
}

struct NumberFormatOptions {
    style:                  NumberStyle         = NumberStyle.Decimal,
    currency:               const u8[:]         = "",
    currency_display:       CurrencyDisplay     = CurrencyDisplay.Symbol,
    currency_sign:          CurrencySign        = CurrencySign.Standard,
    unit:                   const u8[:]         = "",
    unit_display:           UnitDisplay         = UnitDisplay.Short,
    notation:               NumberNotation      = NumberNotation.Standard,
    compact_display:        CompactDisplay      = CompactDisplay.Short,
    grouping:               NumberGrouping      = NumberGrouping.Auto,
    min_integer_digits:     i32                 = -1,
    min_fraction_digits:    i32                 = -1,
    max_fraction_digits:    i32                 = -1,
    min_significant_digits: i32                 = -1,
    max_significant_digits: i32                 = -1,
    sign_display:           SignDisplay         = SignDisplay.Auto,
    rounding_mode:          RoundingMode        = RoundingMode.HalfExpand,
    rounding_increment:     i32                 = 1,
    trailing_zero_display:  TrailingZeroDisplay = TrailingZeroDisplay.Auto,
    numbering_system:       const u8[:]         = "",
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
    Calendar,
    DateTimeField,
}

enum DisplayNameStyle {
    Long,
    Short,
    Narrow,
}

enum LanguageDisplay {
    Dialect,
    Standard,
}

enum DisplayNameFallback {
    Code,
    None,
}

struct DisplayNamesOptions {
    style:            DisplayNameStyle    = DisplayNameStyle.Long,
    language_display: LanguageDisplay     = LanguageDisplay.Dialect,
    fallback:         DisplayNameFallback = DisplayNameFallback.Code,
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
