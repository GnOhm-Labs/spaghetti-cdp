# Changes made to CDP8 for CDP Render

CDP8 is LGPL 2.1 (github.com/ComposersDesktop/CDP8, commit 28bc42c). The changes fix memory
errors that made programs fail or crash, some every time and many at random. Most were found
with MSVC's AddressSanitizer. All of them, as a patch: `docs/cdp8-fixes.patch`
(`git -C cdp8 apply ../docs/cdp8-fixes.patch`).

## The same mistake in many programs

- `drand48()` (newsfsys and sfsys `osbind.c`) could return exactly 1.0, about once in 32768
  calls, and code that picks a place with `drand48() * n` then went one past the end.
- Parameter storage held only the settings a program declares, while programs keep working
  values past them (`setup_parameter_storage_and_constants`, about 140 copies).
- Too little room in the lists of sound buffers, parameter ranges and defaults, input file
  sizes, and output peaks.

## Single programs

- modify: convolution buffer (ap_modify), stadium echo (delay), shudder's file name (pan),
  granulator writing past its buffer end (granula1).
- mchiter: output buffer size, and a `realloc` of the wrong pointer (freed memory was used).
- psow, tweet: looked before the first cut.
- frfractal (mono tail), filter (iterated filter on long sounds), strands, synspline, synfilt,
  specenv, specfnu (squeeze), packet (full centring), partition (long blocks), quirk, madrid,
  suppress, combine (spectrum mean), hilite (arpeggio), texture5 (end splice), rotor,
  mchanrev, envel (squeezed envelope), cut (inserted silence), tklib1 (one-letter levels).

Changed lines mostly carry a "CDP Render" comment.

## Settings and envelopes that did nothing (found by sweeping every control)

- cascade (`science/cascade.c`): the clock never moved, so only the first value of an envelope
  was read.
- hilite arpeggio: the list of sustaining notes was never cleared, giving garbage levels that
  differed from run to run.
- glisten: the random pitch shift always came out as 0.
- psow space: a negative separation was turned positive.
- distort reform (exaggerate): ran off the end of a sound with fully silent stretches.
- distort delete (keep strongest, delete weakest): crashed at some ends of file.

- filter banks: the level test used up the Q envelope, so the output held its last value.

## Open problems

### Filter banks clip at low Q (2026-12-26)

Not fixed yet: it is not certain what CDP intends here.

- Where: `filter bank` (the harmonic, odd, subharmonic, offset, even spaced and interval banks),
  `filter_process` in `cdp8/dev/filter/filters0.c`. The other filter banks were not checked for
  this.
- What happens: at low Q the output clips, with or without an envelope. Seen with Q 1,
  low 110, high 4000, tail 0.5, at gain 4, 1 and 0.3 (peak 1.0, input peak 0.84). At Q 1000,
  gain 4, it does not clip.
- Likely cause: the trial run that measures the output level clips too, so the correction
  `gain *= inmaxsamp/outmaxsamp` comes out too weak.
- Possible fix: run the trial at a very small gain so it cannot clip. The output then matches
  the input level, but the gain setting would do almost nothing, so it could become a plain
  output level.

Open question:

> In CDP's filter bank, low Q values clip even with the gain turned down. The level matching
> seems to fail because its test run clips. Is that intended (is the clipping part of the
> sound you expect), or should the output always match the input level? And if it should
> match, what should the gain setting do?
