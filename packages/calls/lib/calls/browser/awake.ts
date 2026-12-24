// Keeps a phone's screen on during a call. Once a phone sleeps, its browser
// soon suspends the page and the call drops.
//
// The browser takes the lock back whenever the page is hidden, so coming back
// asks for it again. Browsers without the feature, and phones saving battery,
// refuse; the call goes on without it.
export class ScreenAwake {
  private wanted = false;
  private asking = false;
  private lock?: WakeLockSentinel;

  constructor() {
    document.addEventListener("visibilitychange", () => void this.update());
  }

  keep(wanted: boolean) {
    if (wanted === this.wanted) return;
    this.wanted = wanted;
    void this.update();
  }

  private async update() {
    if (!this.wanted) {
      const lock = this.lock;
      this.lock = undefined;
      await lock?.release().catch(() => {});
      return;
    }
    if (this.asking || document.visibilityState !== "visible") return;
    if (this.lock && !this.lock.released) return;
    this.asking = true;
    try {
      this.lock = await navigator.wakeLock?.request("screen");
    } catch {
      // Refused: the screen follows the phone's own setting.
    } finally {
      this.asking = false;
    }
    // The call may have ended while the browser was answering.
    if (!this.wanted) await this.update();
  }
}
