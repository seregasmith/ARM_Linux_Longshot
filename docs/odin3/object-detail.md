# Object detail and visibility on Odin 3

## What the controls change

The [View distance mod](../../game/mods/detail/mod.toml) has separate
controls for scenery and vegetation. The [model hooks](../../game/mods/detail/src/lib.rs)
scale the scene coefficient when a model reads it. They leave models with
progressive transitions, including trees, at their original coefficient.
Tree and bush distance also affects low tree shadows. It can change which
objects appear. A faster setting can therefore change the picture.

## Test method

Use the two [entrance views](geometry-visibility.md) with no movement or
camera input. Keep the existing cache and the installed Turnip driver.
Use handheld mode, GSR 2, 1536 × 864 input and output and dynamic resolution
off. Confirm three prepared pipeline hits and three vertex lifetime changes.
Use private profiles and read each changed setting back from the game.
Auto is the profile's choice. Do not assume it always means 100%.

Warm up for at least 45 seconds. Allow seven seconds after each change.
In each scene, test the following settings in order. Change one control at
a time and leave the other on Auto.

1. Auto, object 75%, object 200%, foliage 60%, Auto. Use 32 seconds per
   setting and four separate frames of pipeline statistics after each window.
2. Foliage 60%, Auto, foliage 75%, object 100%, foliage 60%. Use 46 seconds
   per setting and three separate frames of pipeline statistics.

Keep complete 120-frame timing intervals at 1,050 MHz. Exclude skipped draws,
translation, pipeline waits, concurrent jobs and CPU, memory or I/O pressure
above 20%, 1% or 10% respectively. Calculate FPS from the mean frame time.
Draw queries and timing intervals are separate. A single entrance does not
represent a full route. Draw counts can change over time at a fixed camera.

## Standard renderer

The table gives mean GPU time in milliseconds per frame, FPS and the
number of clean intervals. Settings are in launch order.

| First launch | Market ms | FPS | Intervals | Kakariko ms | FPS | Intervals |
|---|---:|---:|---:|---:|---:|---:|
| Auto | 45.00 | 18.95 | 4 | 42.32 | 20.33 | 5 |
| Object 75% | 45.03 | 18.95 | 4 | 42.38 | 20.29 | 4 |
| Object 200% | 48.30 | 17.70 | 4 | 42.34 | 20.36 | 5 |
| Foliage 60% | — | — | 0 | 40.38 | 21.35 | 5 |
| Auto again | 46.03 | 18.64 | 3 | 42.35 | 20.31 | 4 |

CPU pressure exceeded 20% in all four Market foliage intervals.
Use the second launch for the comparison.

| Second launch | Market ms | FPS | Intervals | Kakariko ms | FPS | Intervals |
|---|---:|---:|---:|---:|---:|---:|
| Foliage 60% | 41.22 | 20.79 | 5 | 40.30 | 21.07 | 7 |
| Auto | 45.40 | 18.80 | 6 | 42.29 | 20.24 | 7 |
| Foliage 75% | 42.06 | 20.18 | 5 | 40.87 | 21.05 | 7 |
| Object 100% | 46.03 | 18.61 | 6 | 42.41 | 20.27 | 7 |
| Foliage 60% again | 42.00 | 20.31 | 1 | 40.27 | 21.42 | 7 |

The first Market launch returned to Auto with about 170 more draws per
frame and 1.03 ms more GPU time. Small changes of that size are uncertain.
The 60% repeat in Market has only one clean interval. Each scene had
one launch per sequence. Intervals within a launch are correlated.

### Vertex invocations in mesh draws

These are averages from three query frames per setting in the second
launch. The counts cover all mesh draws. They do not identify individual
trees. The conventional indexed draws use a separate path.

| Tree and bush distance | Market | Kakariko |
|---|---:|---:|
| Auto | 335,796 | 453,683 |
| 75% | 185,755 | 384,809 |
| 60%, first | 145,550 | 352,101 |
| 60%, repeat | 146,040 | 348,082 |

```text
Mesh vertex invocations per frame     One block ≈ 20,000
Market     Auto █████████████████        336k
            75% █████████                186k
            60% ███████                  146k
Kakariko   Auto ███████████████████████  454k
            75% ███████████████████      385k
            60% ██████████████████       352k
```

In Kakariko, mesh fragment invocations went from 1.79 million on Auto
to 1.87 million at 60% in the first window. GPU time still fell. In
Market the corresponding counts fell from 603,229 to 532,785. The
benefit tracks the reduction in geometry in both scenes.

## Projected size of the three expensive programs

The first broad capture timed out during preparation. Exclude it. A
temporary diagnostic renderer used transform feedback to measure the
three [shared vertex programs](vertex-read-lifetime.md) separately from
the FPS runs. Replay eligible single-instance indexed triangle lists with
rasterization off and the existing vertex-stage safety checks. Use only
draws with a full-size depth target. Each draw is a unit of measurement.
One draw can contain several objects, or part of one object.

Use the last three query frames per setting after pipeline preparation.
Project the triangle corners onto a 1536 × 864 viewport. Count triangles
with all three corners inside the horizontal and vertical clip bounds
and positive clip W. Exclude areas below 0.000001 square pixel from
the size fractions. The projected areas precede face culling, depth
tests and occlusion. They can overlap. They do not measure screen coverage.

| Setting | Market submitted triangles | Under 1 pixel² | Kakariko submitted triangles | Under 1 pixel² |
|---|---:|---:|---:|---:|
| Auto | 29,283 | 48.5% | 19,048 | 23.9% |
| Object 200% | 37,595 | 59.5% | 18,900 | 24.1% |
| Object 75% | 28,980 | 48.1% | 19,053 | 24.1% |
| Object 100% | 29,026 | 48.4% | 18,755 | 24.1% |
| Foliage 60% | 29,195 | 48.4% | 18,755 | 24.1% |
| Auto again | 29,090 | 48.4% | 18,752 | 23.9% |

Use mean clip W per draw as a relative depth estimate within these
programs. Use the first Auto sample to set each scene's quartiles.
This does not give distances in metres or identify particular buildings.

| Auto, per frame | Draws | Submitted triangles | Under 1 pixel² | Fragment invocations |
|---|---:|---:|---:|---:|
| Market, nearest quarter | 17.0 | 7,126 | 53.1% | 8,329 |
| Market, farthest quarter | 17.0 | 5,288 | 45.9% | 1,224 |
| Kakariko, nearest quarter | 8.0 | 4,335 | 26.3% | 12,891 |
| Kakariko, farthest quarter | 7.3 | 8,662 | 2.0% | 272 |

In Market, 200% added 8,312 triangles to the selected programs and the
number below one square pixel increased by about 8,200. The farthest
quarter stayed near 5,200 submitted triangles. Small triangles were
common at both ends of the depth range. At 75%, triangle counts were
within the spread of the Auto and 100% controls.

In Kakariko, five draws each submitted 1,365 triangles at every tested
setting. Four of the five had zero fragment invocations in each retained
frame. Of their 6,041 triangles fully inside the horizontal and vertical
bounds per frame, only 86 were below one square pixel. Test visibility,
face orientation, depth and material state before changing these models.
A zero fragment count does not prove that the renderer can omit a draw.

## Recommendation

Keep Object detail distance on Auto. Test Tree and bush distance at
75% for play. It saved 3.34 ms in Market and 1.42 ms in Kakariko in
the second launch. The 60% samples gave the largest GPU savings.
Check transitions, low tree shadows and missing vegetation along a
moving route before changing a default. No visual comparison was made.
