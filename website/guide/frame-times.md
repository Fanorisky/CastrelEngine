<script setup>
import FrameReport from '../.vitepress/theme/FrameReport.vue'
</script>

# Reading frame times

A game can average 60 FPS and still freeze for a moment. Run the game with `rook run .`, press **F3** and choose **Record 10 s** just before a section that stutters. Open the saved JSON report below.

## Inspect a frame

Try **Slowest frame** and **Most GC time**. The example uses two frames from a 60 FPS allocation test on a software OpenGL driver. The longest frame spent 89.07 ms waiting and ran no collection. The frame with 7.89 ms of garbage collection still fit inside 16.67 ms.

<FrameReport />

Each vertical tick marks the target for that frame. The bars overlap in time. For example, `swapMillis` is part of `wait`. Adding them would count the swap twice.

## Record a whole run

To catch a stall at startup, run one of these commands from the project directory. Close the game normally to finish the report.

::: code-group

```sh [Linux]
CASTREL_DEBUG_REPORT=report.json rook run .
```

```powershell [PowerShell]
$env:CASTREL_DEBUG_REPORT = "report.json"
try { rook run . } finally { Remove-Item Env:CASTREL_DEBUG_REPORT }
```

:::

Keep the JIT running for this test. Use [`--profile`](/guide/debugging#find-slow-code) separately when you need interpreter instruction counts. Before sharing a report, check the device details, driver messages and any labels you added with `debug.mark` or `debug.measure`.

## Look for the cause

At 60 FPS the target is 16.67 ms per frame. At 120 FPS it is 8.33 ms. F3 shows the last 120 frames. The report summary covers the recording. A P99 of 24 ms means at least 99% of those frames took 24 ms or less. A single much slower frame can still slip past P99.

| What stands out | What to check next |
| --- | --- |
| Large `wait` | Check `swapMillis`. The rest can include the frame limiter, editor pacing or time waiting for the OS to run the game again. Some waiting is normal when a frame finishes early. |
| Large `gcMillis` | Check `allocations` and `reclaimed`. Try reusing a temporary array or object, then replay the same input. `gcMarkMillis` and `gcCleanupMillis` split the pause into tracing and cleanup. |
| Large `gcSweepMillis` | Compare a second run with `gcBudgetMicros` set to zero. This disables the work between frames. Later allocations may have more work to do. |
| Large `game` or `engine` | [Measure a section](/guide/debugging#find-slow-code) and check draw counts, texture uploads and shader compilation on the same frame. |
| Large `previewReadbacks` | Check `previewBytes` and compare the [editor preview](#run-a-game-in-caside) with the standalone window. Copying pixels back from the GPU can stall rendering. |

`summary.overBudget` counts every interval over its target, even a small miss. `gcOverBudget` counts the ones that also had a collection. A 0.02 ms collection explains very little of a 30 ms frame. To analyze a report in your own code, use `columns` for the order of values in each row of `frames`.

## Tearing and uneven motion

A horizontal break in a moving object can be screen tearing. If the whole picture holds still and then jumps forward, check for a long frame. Try the moving stripe below in a standalone window on the target display. An offscreen test or a screenshot cannot establish how a monitor scanned out the picture.

```rook
import game
import game.display as display

class Stripe extends App {
    var x: Float = 0

    override fn init() { print(display.vsync()) }

    override fn update(dt: Float) {
        this.x += 160 * dt
        if this.x >= 320 { this.x -= 320 }
    }

    override fn draw() {
        clear(0x231733)
        rect(this.x, 0, 6, 180, 0xff9a6b)
    }
}

fn main() {
    let config = GameConfig(320, 180, "Motion test", 3)
    config.vsync = true
    config.targetFPS = 60
    config.gcBudgetMicros = 250
    config.skipHiddenDraws = true
    runWithConfig(Stripe(), config)
}
```

Both `runWithConfig` and [custom loops](/guide/game-loop#write-your-own-loop) request VSync by default. On a 120 Hz display Castrel can request a swap every second refresh for a 60 FPS game. If the driver only accepts one refresh, Castrel uses a timer to limit the rate. A timer alone cannot prevent tearing. Check [`display.vsync()`](/guide/window#fullscreen-and-size) on the device.

The default sweep budget is 250 **microseconds**, or 0.25 ms. CastleVM checks the clock between 64 KiB blocks, so a step can run longer. Tracing live objects and releasing resources during a full collection still pause the game thread. [CastleVM's runtime guide](https://github.com/Fanorisky/CastleVM/blob/main/docs/runtime.md#sweeping-between-frames) explains what the sweep can do ahead of time.

## Run a game in CASIDE

Keep [CASIDE](https://github.com/Fanorisky/CASIDE#run-from-source) beside the CastrelEngine checkout so it can find `examples/panels`. Once you have [built Castrel](/guide/installation), start the editor from the CASIDE directory.

```sh
export CASIDE_ROOK="$(cd ../CastrelEngine/build && pwd)/rook"
"$CASIDE_ROOK" run . -- ../CastrelEngine/examples/chess
```

1. Press **Ctrl+Shift+P**, choose **Run beside the files** and press **Ctrl+F5**. Click the game to play.
2. Press **Shift+Esc** to edit. Save with **Ctrl+S** to [reload compatible changes](/guide/debugging#hot-reload).
3. Press **Ctrl+Shift+R** to open **Performance**. Click **Record 10 s** and open the saved report. Hover over a bar to inspect its slowest frame.

![CASIDE Performance showing a spike in the allocation test, with frame percentiles and collection totals](/media/caside-performance.webp)

The toolbar counts pictures that reach the editor. **Performance** measures the game itself. With auto quality on, typing can reduce the preview to 30 pictures per second while the game keeps updating at 60. A hidden game tab normally stops requesting pictures. Focusing the game restores full quality. Live measurements and recordings request full quality even when the game tab is hidden.

The stripe example opts into `skipHiddenDraws` because all motion happens in `update`. Leave it off if `draw` or `drawUI` also advances the game, handles input or updates a render target that the simulation reads.

Hover over the screen size above the preview to check the transfer method. Compatible Linux EGL drivers can share a texture through DMA-BUF. Other setups copy pixels through shared memory. To compare the two paths, start CASIDE with `CASTREL_SHARED_TEXTURES=0` and repeat the same [replay](/guide/testing#replays).
