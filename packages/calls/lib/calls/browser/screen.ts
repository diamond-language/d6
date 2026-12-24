// How a screen share is captured and sent: what to ask the browser for, and
// how much of the sharer's upload each viewer's copy may use.

// "motion" keeps games and video smooth and lets the picture soften when the
// connection is short. "detail" keeps text sharp and drops frames instead.
export type ShareMode = "motion" | "detail";

export function loadShareMode(key: string, fallback: ShareMode): ShareMode {
  try {
    const saved = localStorage.getItem(key);
    return saved === "detail" || saved === "motion" ? saved : fallback;
  } catch {
    return fallback;
  }
}

export function saveShareMode(key: string, mode: ShareMode) {
  try {
    localStorage.setItem(key, mode);
  } catch {
    // Private windows may refuse storage; the choice still holds this session.
  }
}

export function videoConstraints(mode: ShareMode): MediaTrackConstraints {
  return {
    width: { max: 1920 },
    height: { max: 1080 },
    frameRate: mode === "motion" ? { ideal: 60, max: 60 } : { ideal: 15, max: 30 },
  };
}

// The parts of getDisplayMedia that TypeScript's types don't have yet.
type ShareOptions = DisplayMediaStreamOptions & {
  systemAudio?: "include" | "exclude";
  windowAudio?: "exclude" | "window" | "system";
};

// The sound goes out as it is: the filters meant for a microphone would
// cut music and game sound to pieces.
//
// The whole computer's sound includes the call, so everyone would hear
// themselves echoed. It's only offered where the browser can leave this
// page's own sound out. A shared tab or window never has that problem.
export function shareOptions(
  mode: ShareMode,
  canLeaveOutCall: boolean,
  sound = true,
): ShareOptions {
  if (!sound) return { video: videoConstraints(mode), audio: false };
  return {
    video: videoConstraints(mode),
    audio: {
      echoCancellation: false,
      noiseSuppression: false,
      autoGainControl: false,
      ...(canLeaveOutCall ? { restrictOwnAudio: true } : {}),
    } as MediaTrackConstraints,
    systemAudio: canLeaveOutCall ? "include" : "exclude",
    windowAudio: "window",
  };
}

export function browserCanLeaveOutCall() {
  const supported = navigator.mediaDevices.getSupportedConstraints() as Record<string, boolean>;
  return !!supported.restrictOwnAudio;
}

const MBPS = 1_000_000;

// Each viewer gets a separate copy, so the sharer's upload is split between
// them: 8 Mbps each, enough for 1080p at 60 frames, for one or two viewers,
// then less each as more join.
export function shareBitrate(viewers: number) {
  const each = (16 * MBPS) / Math.max(1, viewers);
  return Math.round(Math.min(8 * MBPS, Math.max(2 * MBPS, each)));
}

// The stream with a person's microphone. A shared screen can carry sound
// too, so it doesn't count.
export function microphoneStream(streams: Iterable<MediaStream>, screenStream: string | null) {
  for (const stream of streams) {
    if (stream.id !== screenStream && stream.getAudioTracks().length > 0) return stream;
  }
  return undefined;
}

// Chromium starts video near 300 kbps and takes half a minute to work up to
// a sharp 1080p picture. This hint in the other side's description makes it
// start at the given speed; it still slows down if the connection can't keep
// up. Other browsers ignore it.
export function withStartBitrate(sdp: string, kbps: number) {
  const hint = `x-google-start-bitrate=${kbps}`;
  return sdp
    .split(/(?=^m=)/m)
    .map((section) => {
      if (!section.startsWith("m=video")) return section;
      return section
        .replace(/^a=rtpmap:(\d+) (?:VP8|VP9|H264|AV1)\/90000\r\n/gm, (line, type: string) =>
          section.includes(`a=fmtp:${type} `) ? line : `${line}a=fmtp:${type} ${hint}\r\n`,
        )
        .replace(/^(a=fmtp:(\d+) )(?!apt=|x-google-)(.*)$/gm, `$1${hint};$3`);
    })
    .join("");
}
