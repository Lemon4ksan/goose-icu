// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Standalone ECMA-402 & Unicode demonstration for goose-icu.
import std;
import icu from "..";

fn main() {
    guard icu::is_available() else {
        print("System ICU unavailable (backend=", icu::backend_name(), ")");
        return;
    }

    var buf: u8[256] = [0; 256];
    let vn, verr = icu::version(buf[..]);
    assert(verr == icu::IcuError.Ok);
    print("backend=", icu::backend_name(), " icu_version=", buf[..vn]);

    let cn, cerr = icu::canonicalize_locale("zh_hans_cn", buf[..]);
    assert(cerr == icu::IcuError.Ok);
    print("canonicalize(zh_hans_cn)=", buf[..cn]);

    var nf, nerr = icu::number_format_open(
        "en-US",
        icu::NumberFormatOptions {
            style:    icu::NumberStyle.Currency,
            currency: "USD",
            ..
        },
    );
    assert(nerr == icu::IcuError.Ok);
    defer icu::number_format_close(nf);
    let fn_len, ferr = icu::number_format_f64(nf, 12345.67, buf[..]);
    assert(ferr == icu::IcuError.Ok);
    print("currency(en-US, USD)=", buf[..fn_len]);

    var pr, perr = icu::plural_rules_open("ru-RU", icu::PluralType.Cardinal);
    assert(perr == icu::IcuError.Ok);
    defer icu::plural_rules_close(pr);
    let p1, e1 = icu::plural_rules_select_name(pr, 1.0);
    let p2, e2 = icu::plural_rules_select_name(pr, 2.0);
    let p5, e5 = icu::plural_rules_select_name(pr, 5.0);
    assert(e1 == icu::IcuError.Ok && e2 == icu::IcuError.Ok && e5 == icu::IcuError.Ok);
    print("plural(ru-RU): 1=", p1, " 2=", p2, " 5=", p5);

    let un, uerr = icu::to_upper("tr-TR", "istanbul", buf[..]);
    assert(uerr == icu::IcuError.Ok);
    print("to_upper(tr-TR, istanbul)=", buf[..un]);
}
