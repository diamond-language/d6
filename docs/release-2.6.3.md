# d6 2.6.3

2.6.3 is 2.6.2 with one security fix, in `d6-window`, the helper behind the `window` cut's desktop windows.

**If you use the `window` cut, upgrade both `d6-lang` and `d6-lang-window`.** Nothing else changes.

## The fix

A page shown in a frame could call the d6 functions that the app offers its own page, whichever site
the frame came from. The helper now takes calls only from the app's own page, not from a frame.
Desktop apps that show no frames weren't affected.

The fix is in the helper, so updating the cut alone does not bring it. Your app's code needs no change, but the
computers it runs on need the new `d6-window`.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.6.3).
