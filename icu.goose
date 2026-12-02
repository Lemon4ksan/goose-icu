// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// goose-icu - Cross-platform Unicode and ECMA-402 internationalization runtime
// for Goose backed dynamically by System ICU (`icu.dll` on Windows,
// `libicuuc`/`libicui18n` on Linux, `libicucore.dylib` on macOS).
namespace icu;

import std;

import icu.types;
import icu.ffi;
import icu.locale;
import icu.collator;
import icu.number_format;
import icu.datetime;
import icu.plurals_reltime;
import icu.list_display;
import icu.text;
