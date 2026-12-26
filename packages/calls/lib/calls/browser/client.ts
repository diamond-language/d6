import { ScreenAwake } from "./awake";
import { type MediaAccess, MediaServer, type VideoSize } from "./media";
import {
  browserCanLeaveOutCall,
  loadShareMode,
  microphoneStream,
  type ShareMode,
  saveShareMode,
  shareBitrate,
  shareOptions,
  videoConstraints,
  withStartBitrate,
} from "./screen";

// The browser side of the calls cut: voice and video calls. The server says
// over the app's calls socket who is in the call and how the audio and video
// travel:
//
// - Through a media server, when it runs one (media.ts). Each browser
//   sends its tracks once.
// - Otherwise straight between browsers (or through the TURN relay), with one
//   RTCPeerConnection per other participant and signaling over the same
//   socket. Peers use the "perfect negotiation" pattern, so either side can
//   add or drop a camera at any time without the two offers colliding.
//
// Make one client for the whole page, so a call keeps going while the user
// moves around the app. It has no user interface and no framework: subscribe()
// and getSnapshot() are what React's useSyncExternalStore takes.
//
// Apps keep a copy of this directory; change it in the cut, not in the copy.

// The room to join. An app can keep more about it, such as the page it's on.
export type CallRoom = { id: string; name: string };

export type CallOptions = {
  // Where the server upgrades the calls socket, such as "/calls".
  path: string;
  // The app's name, for messages the user sees.
  appName: string;
  // Prefix for what this browser remembers in localStorage, such as "notes.calls".
  storage: string;
  // Shown when the server ends the call without saying why.
  endedMessage?: string;
  // Offer the sound of a shared screen too. Off unless set.
  screenSound?: boolean;
  // How to share a screen until the user picks: "detail" unless set.
  shareMode?: ShareMode;
  // The camera picture to ask for, as its height: 720 unless set.
  cameraHeight?: number;
  // Which of a phone's cameras to open first: "user" (the front one) or
  // "environment" (the back one). The browser picks unless set.
  cameraFacing?: CameraFacing;
  // What the microphone is for: "voice" unless set, which removes echo and
  // background noise. "music" sends the sound of the room as it is.
  microphoneSound?: MicrophoneSound;
};

export type CameraFacing = "user" | "environment";
export type MicrophoneSound = "voice" | "music";

// What the server lets this person send. Nothing means they only watch.
export type Transmit = "microphone" | "camera" | "screen";
const EVERYTHING: Transmit[] = ["microphone", "camera", "screen"];

export type JoinOptions = {
  // Join without asking for the microphone, for someone who came to watch.
  // toggleMute() asks for it if they may talk later on.
  watch?: boolean;
};

type Participant = {
  id: string;
  userId: string;
  name: string;
  muted: boolean;
  deafened: boolean;
  video: boolean;
  screen: boolean;
  cameraStream: string | null;
  screenStream: string | null;
  transmit: Transmit[];
};

export type CallPeer = Participant & {
  audio?: MediaStream;
  camera?: MediaStream;
  screenShare?: MediaStream;
  speaking: boolean;
  connection: RTCPeerConnectionState;
};

export type CallState<Room extends CallRoom = CallRoom> = {
  status: "idle" | "connecting" | "connected" | "reconnecting";
  room?: Room;
  error?: string;
  selfId?: string;
  muted: boolean;
  deafened: boolean;
  // True when the browser gave no microphone, so the user can only listen.
  listenOnly: boolean;
  // What this user may send now. It can change during the call.
  transmit: Transmit[];
  // How many people only watch. They aren't among the peers.
  viewers: number;
  camera?: MediaStream;
  screen?: MediaStream;
  speaking: boolean;
  peers: CallPeer[];
  // User ids this person muted for themselves. Remembered across calls.
  silenced: string[];
  // User ids whose shared screen this person muted, until the call ends.
  silencedShares: string[];
  shareMode: ShareMode;
};

type Link = {
  // Unset when a media server carries the call.
  pc?: RTCPeerConnection;
  polite: boolean;
  makingOffer: boolean;
  ignoreOffer: boolean;
  senders: { camera?: RTCRtpSender; screen?: RTCRtpSender; screenAudio?: RTCRtpSender };
  streams: Map<string, MediaStream>;
  info: Participant;
  speaking: boolean;
};

type Signal = { description?: RTCSessionDescriptionInit; candidate?: RTCIceCandidateInit };

function loadSilenced(key: string): string[] {
  try {
    const saved = JSON.parse(localStorage.getItem(key) ?? "[]");
    return Array.isArray(saved) ? saved.filter((id) => typeof id === "string") : [];
  } catch {
    return [];
  }
}

const idle: Omit<CallState<never>, "silenced" | "shareMode"> = {
  status: "idle",
  // Listed so that leaving clears them: what the last call had must not carry
  // over, least of all its camera.
  room: undefined,
  selfId: undefined,
  camera: undefined,
  screen: undefined,
  muted: false,
  deafened: false,
  listenOnly: false,
  transmit: EVERYTHING,
  viewers: 0,
  speaking: false,
  peers: [],
  silencedShares: [],
};
// The server closes with 1008 when it refuses or removes someone; any other
// close is a network problem worth reconnecting through.
const POLICY_CLOSE = 1008;
// Speech has to rise above this level to count. Once it does, the speaker
// stays lit for SPEAKING_HOLD_MS, so pauses between words don't flicker.
const SPEAKING_LEVEL = 0.05;
const SPEAKING_HOLD_MS = 700;

export class CallClient<Room extends CallRoom = CallRoom> {
  private state: CallState<Room>;
  private readonly silencedKey: string;
  private readonly shareModeKey: string;
  private listeners = new Set<() => void>();
  private socket?: WebSocket;
  private token = "";
  private iceServers: RTCIceServer[] = [];
  private microphone?: MediaStream;
  private links = new Map<string, Link>();
  private media?: MediaServer;
  private retry?: ReturnType<typeof setTimeout>;
  private watchdog?: ReturnType<typeof setTimeout>;
  private pinger?: ReturnType<typeof setInterval>;
  private delay = 1_000;
  private audioContext?: AudioContext;
  private meters = new Map<MediaStream, AnalyserNode>();
  // Smoothed mic level per participant ("self" or a peer id), 0 to 1.
  // Kept out of React state: meters read it every frame without re-rendering.
  private levels = new Map<string, number>();
  private meterTimer?: ReturnType<typeof setInterval>;
  // Each join gets a number, so callbacks from an older join do nothing.
  private generation = 0;
  private refreshing = false;
  private openingMicrophone = false;
  private videoSizes = new Map<string, VideoSize>();
  // Off for the next share after the browser failed to capture sound.
  private shareSound = true;
  private facing?: CameraFacing;
  private awake = new ScreenAwake();

  constructor(private readonly options: CallOptions) {
    this.facing = options.cameraFacing;
    this.silencedKey = `${options.storage}.silenced`;
    this.shareModeKey = `${options.storage}.share-mode`;
    this.state = {
      ...idle,
      silenced: loadSilenced(this.silencedKey),
      shareMode: loadShareMode(this.shareModeKey, options.shareMode ?? "detail"),
    };
    // A backgrounded tab can lose its socket, and phones stop the camera
    // and mic. Coming back reconnects at once and replaces dead tracks.
    document.addEventListener("visibilitychange", () => {
      if (document.visibilityState !== "visible" || this.state.status === "idle") return;
      if (this.state.status === "reconnecting") {
        clearTimeout(this.retry);
        this.delay = 1_000;
        this.connect(this.generation);
      }
      void this.refreshMedia();
    });
  }

  subscribe = (listener: () => void) => {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  };

  getSnapshot = () => this.state;

  // Mutes one person for this user only; nobody else hears a difference.
  toggleSilenced(userId: string) {
    const silenced = this.state.silenced.includes(userId)
      ? this.state.silenced.filter((id) => id !== userId)
      : [...this.state.silenced, userId];
    try {
      localStorage.setItem(this.silencedKey, JSON.stringify(silenced));
    } catch {
      // Private windows may refuse storage; the mute still holds this session.
    }
    this.set({ silenced });
  }

  toggleShareSound(userId: string) {
    const { silencedShares } = this.state;
    this.set({
      silencedShares: silencedShares.includes(userId)
        ? silencedShares.filter((id) => id !== userId)
        : [...silencedShares, userId],
    });
  }

  // Applies to the next share, and to the one running now.
  setShareMode(shareMode: ShareMode) {
    saveShareMode(this.shareModeKey, shareMode);
    this.set({ shareMode });
    const track = this.state.screen?.getVideoTracks()[0];
    if (!track) return;
    track.contentHint = shareMode;
    // The browser may refuse a new frame rate; the share goes on at the old one.
    track.applyConstraints(videoConstraints(shareMode)).catch(() => {});
    if (this.state.screen) void this.media?.setShareMode(this.state.screen, shareMode);
    this.tuneShares();
  }

  private set(patch: Partial<CallState<Room>>) {
    this.state = { ...this.state, ...patch };
    this.awake.keep(this.state.status !== "idle");
    for (const listener of this.listeners) listener();
  }

  async join(token: string, room: Room, { watch = false }: JoinOptions = {}) {
    if (this.state.room?.id === room.id && this.state.status !== "idle") return;
    this.leave();
    const generation = ++this.generation;
    this.token = token;
    this.set({ ...idle, status: "connecting", room });
    if (typeof RTCPeerConnection === "undefined" || !window.isSecureContext) {
      this.leave("Calls need HTTPS or localhost and a browser with WebRTC.");
      return;
    }
    // AudioContext needs a user gesture, and join always follows a click.
    if (typeof AudioContext !== "undefined") this.audioContext = new AudioContext();
    let microphone: MediaStream | undefined;
    let listenOnly = false;
    if (!watch) {
      try {
        microphone = await this.openMicrophone();
      } catch {
        listenOnly = true;
      }
    }
    if (generation !== this.generation) {
      stopTracks(microphone);
      return;
    }
    this.microphone = microphone;
    this.set({ listenOnly, muted: !microphone });
    this.applyMute();
    this.startMeters();
    this.connect(generation);
  }

  leave(error?: string) {
    this.generation++;
    this.token = "";
    clearTimeout(this.retry);
    clearTimeout(this.watchdog);
    clearInterval(this.pinger);
    clearInterval(this.meterTimer);
    const socket = this.socket;
    this.socket = undefined;
    socket?.close();
    this.closeLinks();
    for (const stream of [this.microphone, this.state.camera, this.state.screen]) {
      stopTracks(stream);
    }
    this.microphone = undefined;
    this.meters.clear();
    this.levels.clear();
    this.videoSizes.clear();
    void this.audioContext?.close();
    this.audioContext = undefined;
    this.delay = 1_000;
    this.shareSound = true;
    this.set({ ...idle, error });
  }

  dismissError() {
    this.set({ error: undefined });
  }

  toggleMute() {
    if (this.state.listenOnly || !this.may("microphone")) return;
    if (!this.microphone) {
      void this.startMicrophone();
      return;
    }
    // Unmuting while deafened undeafens too, the way people expect.
    const muted = !this.state.muted;
    this.set({ muted, deafened: muted ? this.state.deafened : false });
    this.applyMute();
    this.sendState();
  }

  toggleDeafen() {
    const deafened = !this.state.deafened;
    this.set({ deafened, muted: deafened || !this.microphone ? true : this.state.muted });
    this.applyMute();
    this.sendState();
  }

  private may(kind: Transmit) {
    return this.state.transmit.includes(kind);
  }

  // How big a picture to receive from someone, when a media server carries the
  // call: "low" for a small tile, "high" for the main one, "off" for one that
  // isn't on the page. "high" until set.
  setVideoSize(id: string, kind: "camera" | "screen", size: VideoSize) {
    this.videoSizes.set(`${id} ${kind}`, size);
    this.media?.setVideoSize(id, kind, size);
  }

  // The first unmute of someone who joined to watch.
  private async startMicrophone() {
    if (this.openingMicrophone) return;
    this.openingMicrophone = true;
    const generation = this.generation;
    try {
      const microphone = await this.openMicrophone();
      if (generation !== this.generation || !this.may("microphone")) {
        stopTracks(microphone);
        return;
      }
      this.microphone = microphone;
      this.meter(microphone);
      this.set({ muted: false, deafened: false });
      this.applyMute();
      void this.media?.publish("microphone", microphone, this.state.shareMode);
      const track = microphone.getAudioTracks()[0];
      for (const { pc } of this.links.values()) if (track) pc?.addTrack(track, microphone);
      this.sendState();
    } catch {
      if (generation === this.generation)
        this.set({
          error:
            "Your browser didn’t give access to a microphone. Allow it in the site permissions, then try again.",
        });
    } finally {
      this.openingMicrophone = false;
    }
  }

  // Turns off whatever this user may no longer send. Nothing ever turns on by
  // itself: a new permission only lets them press the button.
  private applyTransmit(transmit: Transmit[]) {
    this.set({ transmit });
    if (!this.may("microphone") && this.microphone) {
      void this.media?.unpublish(this.microphone);
      this.meters.delete(this.microphone);
      stopTracks(this.microphone);
      this.microphone = undefined;
      this.set({ muted: true, speaking: false });
      this.sendState();
    }
    if (!this.may("camera") && this.state.camera) this.stopShare("camera");
    if (!this.may("screen") && this.state.screen) this.stopShare("screen");
  }

  // The browser may still be asking for permission when the user leaves this
  // call and joins another, so a stream belongs to the call that asked for it.
  async toggleCamera() {
    const generation = this.generation;
    if (this.state.camera) {
      this.stopShare("camera");
      return;
    }
    if (!this.may("camera")) return;
    const height = this.options.cameraHeight ?? 720;
    try {
      const stream = await navigator.mediaDevices.getUserMedia({
        video: {
          width: { ideal: Math.round((height * 16) / 9) },
          height: { ideal: height },
          ...(this.facing ? { facingMode: { ideal: this.facing } } : {}),
        },
      });
      this.watchTrack(stream.getVideoTracks()[0]);
      if (
        generation !== this.generation ||
        this.state.camera ||
        this.state.status === "idle" ||
        !this.may("camera")
      ) {
        stopTracks(stream);
        return;
      }
      this.set({ camera: stream });
      void this.media?.publish("camera", stream, this.state.shareMode);
      for (const link of this.links.values()) this.attachShare(link, "camera");
      this.sendState();
    } catch (error) {
      if (generation === this.generation)
        this.set({ error: cameraProblem(error, this.options.appName) });
    }
  }

  // Turns a phone's camera around. Phones open one camera at a time, so the
  // picture stops for a moment while the other one starts.
  async switchCamera() {
    const settings = this.state.camera?.getVideoTracks()[0]?.getSettings();
    const now = settings?.facingMode ?? this.facing ?? "user";
    this.facing = now === "environment" ? "user" : "environment";
    if (!this.state.camera) return;
    this.stopShare("camera");
    await this.toggleCamera();
  }

  async toggleScreen() {
    const generation = this.generation;
    if (this.state.screen) {
      this.stopShare("screen");
      return;
    }
    if (!this.may("screen")) return;
    const sound = !!this.options.screenSound && this.shareSound;
    try {
      const stream = await navigator.mediaDevices.getDisplayMedia(
        shareOptions(this.state.shareMode, browserCanLeaveOutCall(), sound),
      );
      if (
        generation !== this.generation ||
        this.state.screen ||
        this.state.status === "idle" ||
        !this.may("screen")
      ) {
        stopTracks(stream);
        return;
      }
      const picture = stream.getVideoTracks()[0];
      if (picture) picture.contentHint = this.state.shareMode;
      // The browser's own "Stop sharing" button ends the track.
      stream.getVideoTracks()[0]?.addEventListener("ended", () => {
        if (this.state.screen === stream) this.stopShare("screen");
      });
      this.set({ screen: stream });
      // The others learn which stream is the screen before its sound arrives,
      // so they never take it for a microphone.
      this.sendState();
      void this.media?.publish("screen", stream, this.state.shareMode);
      for (const link of this.links.values()) this.attachShare(link, "screen");
      this.tuneShares();
    } catch (error) {
      // Cancelling the picker is not an error worth showing.
      if (error instanceof DOMException && error.name === "NotAllowedError") return;
      if (generation !== this.generation) return;
      // Asking again needs a new click, so the next try leaves out the sound.
      this.set({
        error: sound
          ? "Your browser couldn’t capture the sound. Share again to send the picture without it."
          : "Your browser couldn’t share that. Try another window or screen.",
      });
      this.shareSound = !this.shareSound;
    }
  }

  private async openMicrophone() {
    const voice = this.options.microphoneSound !== "music";
    const stream = await navigator.mediaDevices.getUserMedia({
      audio: {
        echoCancellation: voice,
        noiseSuppression: voice,
        autoGainControl: voice,
        ...(voice ? {} : { channelCount: { ideal: 2 } }),
      },
    });
    this.watchTrack(stream.getAudioTracks()[0]);
    return stream;
  }

  // "ended" fires when the system stops a track, never for track.stop(), so
  // it always means a device went away underneath the call.
  private watchTrack(track: MediaStreamTrack | undefined) {
    track?.addEventListener("ended", () => {
      if (document.visibilityState === "visible") void this.refreshMedia();
    });
  }

  // Replaces any track that died: the mic in place on every peer connection,
  // the camera by turning it off and on again. A screen share needs a fresh
  // click in the browser's picker, so a dead one just stops.
  private async refreshMedia() {
    if (this.refreshing || this.state.status === "idle") return;
    this.refreshing = true;
    const generation = this.generation;
    try {
      const mic = this.microphone?.getAudioTracks()[0];
      if (this.microphone && mic?.readyState === "ended") {
        try {
          const fresh = await this.openMicrophone();
          if (generation !== this.generation || !this.may("microphone")) {
            stopTracks(fresh);
            return;
          }
          const track = fresh.getAudioTracks()[0] ?? null;
          if (track) track.enabled = !this.state.muted;
          for (const link of this.links.values()) {
            const sender = link.pc?.getSenders().find((candidate) => candidate.track === mic);
            await sender?.replaceTrack(track);
            if (generation !== this.generation) {
              stopTracks(fresh);
              return;
            }
          }
          void this.media?.unpublish(this.microphone);
          void this.media?.publish("microphone", fresh, this.state.shareMode);
          this.meters.delete(this.microphone);
          this.microphone = fresh;
          this.meter(fresh);
          this.applyMute();
        } catch {
          if (generation !== this.generation) return;
          this.microphone = undefined;
          this.set({
            listenOnly: true,
            muted: true,
            error: "Your microphone stopped. Rejoin to talk again.",
          });
          this.sendState();
        }
      }
      const camera = this.state.camera?.getVideoTracks()[0];
      if (this.state.camera && camera?.readyState !== "live") {
        this.stopShare("camera");
        await this.toggleCamera();
      }
      const screen = this.state.screen?.getVideoTracks()[0];
      if (this.state.screen && screen?.readyState !== "live") this.stopShare("screen");
    } finally {
      this.refreshing = false;
    }
  }

  private stopShare(kind: "camera" | "screen") {
    const stream = this.state[kind];
    void this.media?.unpublish(stream);
    stopTracks(stream);
    for (const link of this.links.values()) {
      if (!link.pc) continue;
      const sender = link.senders[kind];
      if (sender) {
        link.pc.removeTrack(sender);
        link.senders[kind] = undefined;
      }
      if (kind === "screen" && link.senders.screenAudio) {
        link.pc.removeTrack(link.senders.screenAudio);
        link.senders.screenAudio = undefined;
      }
    }
    this.set({ [kind]: undefined });
    this.sendState();
  }

  private attachShare(link: Link, kind: "camera" | "screen") {
    if (!link.pc) return;
    const stream = this.state[kind];
    const track = stream?.getVideoTracks()[0];
    if (stream && track && !link.senders[kind])
      link.senders[kind] = link.pc.addTrack(track, stream);
    const sound = kind === "screen" ? stream?.getAudioTracks()[0] : undefined;
    if (stream && sound && !link.senders.screenAudio)
      link.senders.screenAudio = link.pc.addTrack(sound, stream);
  }

  // Sets how much upload each viewer's copy of the screen may use, and what
  // gives way first when the connection can't keep up. Runs again whenever
  // someone joins, leaves or finishes connecting.
  private tuneShares() {
    if (!this.state.screen || this.media) return;
    const bitrate = shareBitrate(this.links.size);
    for (const { senders } of this.links.values()) {
      void tuneSender(senders.screen, bitrate, this.state.shareMode);
      void tuneSender(senders.screenAudio, 128_000);
    }
  }

  private applyMute() {
    this.microphone?.getAudioTracks().forEach((track) => {
      track.enabled = !this.state.muted;
    });
  }

  private connect(generation: number) {
    const url = new URL(this.options.path, window.location.href);
    url.protocol = url.protocol === "https:" ? "wss:" : "ws:";
    const socket = new WebSocket(url);
    this.socket = socket;
    this.armWatchdog(10_000);
    socket.onopen = () => {
      if (generation !== this.generation) return;
      const { room, muted, deafened } = this.state;
      if (!room) return;
      socket.send(
        JSON.stringify({
          type: "join",
          token: this.token,
          room: room.id,
          muted,
          deafened,
        }),
      );
      // The server drops a connection it hasn't heard from in 75 seconds, so
      // a browser that vanished stops leaving a frozen tile for everyone else.
      clearInterval(this.pinger);
      this.pinger = setInterval(() => {
        if (socket.readyState === WebSocket.OPEN) socket.send(JSON.stringify({ type: "ping" }));
      }, 15_000);
    };
    socket.onmessage = (event) => {
      if (generation !== this.generation || typeof event.data !== "string") return;
      let message: { type?: string; [key: string]: unknown };
      try {
        message = JSON.parse(event.data);
      } catch {
        return;
      }
      this.armWatchdog(45_000);
      if (message.type === "ready") {
        this.delay = 1_000;
        this.iceServers = (message.iceServers as RTCIceServer[]) ?? [];
        // A reconnect may come back with less than before.
        this.applyTransmit((message.transmit as Transmit[]) ?? EVERYTHING);
        if (message.media) this.joinMedia(message.media as MediaAccess);
        this.set({ status: "connected", selfId: message.id as string });
        // After a reconnect, tracks may have died while the socket was down.
        void this.refreshMedia();
        this.sendState();
      } else if (message.type === "participants") {
        const viewers = (message.viewers as number) ?? 0;
        if (viewers !== this.state.viewers) this.set({ viewers });
        this.syncParticipants(message.participants as Participant[]);
      } else if (message.type === "transmit") {
        this.applyTransmit(message.transmit as Transmit[]);
      } else if (message.type === "signal") {
        void this.receiveSignal(message.from as string, message.data as Signal);
      }
    };
    socket.onclose = (event) => {
      if (generation !== this.generation || socket !== this.socket) return;
      clearTimeout(this.watchdog);
      clearInterval(this.pinger);
      if (event.code === POLICY_CLOSE) {
        this.leave(event.reason || this.options.endedMessage || "You left the call.");
        return;
      }
      // Rejoining gives this browser a new connection id, so every peer
      // connection starts over. The microphone and camera keep running.
      this.closeLinks();
      this.set({ status: "reconnecting", selfId: undefined, peers: [] });
      this.retry = setTimeout(
        () => {
          if (generation === this.generation) this.connect(generation);
        },
        this.delay + Math.random() * 300,
      );
      this.delay = Math.min(this.delay * 2, 15_000);
    };
  }

  // Connects to the media server and sends whatever is already on: after a
  // reconnect, the camera and screen carry over.
  private joinMedia(access: MediaAccess) {
    const socket = this.socket;
    // Starting over gets a new token, and the socket's retries space it out.
    const lost = () => {
      if (this.media === media) socket?.close();
    };
    const media: MediaServer = new MediaServer(
      () => {
        if (this.media === media) this.publishPeers();
      },
      lost,
      this.options.microphoneSound === "music",
    );
    this.media = media;
    for (const [key, size] of this.videoSizes) {
      const [id = "", kind] = key.split(" ");
      media.setVideoSize(id, kind as "camera" | "screen", size);
    }
    media
      .connect(access, this.iceServers)
      .then(async () => {
        if (this.media !== media) return;
        const { camera, screen, shareMode } = this.state;
        if (this.microphone) await media.publish("microphone", this.microphone, shareMode);
        if (camera) await media.publish("camera", camera, shareMode);
        if (screen) await media.publish("screen", screen, shareMode);
      })
      .catch(lost);
  }

  // Everything one person is sending, however it reaches this browser.
  private streamsOf(link: Link) {
    const { info, streams } = link;
    if (this.media) return this.media.streams(info.id);
    return {
      microphone: microphoneStream(streams.values(), info.screenStream),
      camera: info.cameraStream ? streams.get(info.cameraStream) : undefined,
      screen: info.screenStream ? streams.get(info.screenStream) : undefined,
    };
  }

  private armWatchdog(timeout: number) {
    clearTimeout(this.watchdog);
    this.watchdog = setTimeout(() => this.socket?.close(), timeout);
  }

  private send(value: unknown) {
    if (this.socket?.readyState === WebSocket.OPEN) this.socket.send(JSON.stringify(value));
  }

  private sendState() {
    if (this.state.status !== "connected") return;
    const { muted, deafened, camera, screen } = this.state;
    this.send({
      type: "state",
      muted,
      deafened,
      video: !!camera,
      screen: !!screen,
      cameraStream: camera?.id ?? null,
      screenStream: screen?.id ?? null,
    });
  }

  private syncParticipants(list: Participant[]) {
    const selfId = this.state.selfId;
    const present = new Set<string>();
    for (const info of list) {
      if (info.id === selfId) continue;
      present.add(info.id);
      const link = this.links.get(info.id) ?? this.createLink(info.id);
      link.info = info;
    }
    for (const [id, link] of this.links) {
      if (!present.has(id)) {
        link.pc?.close();
        this.links.delete(id);
        this.videoSizes.delete(`${id} camera`);
        this.videoSizes.delete(`${id} screen`);
      }
    }
    this.tuneShares();
    this.publishPeers();
  }

  private createLink(peerId: string): Link {
    const pc = this.media ? undefined : new RTCPeerConnection({ iceServers: this.iceServers });
    const link: Link = {
      pc,
      polite: (this.state.selfId ?? "") < peerId,
      makingOffer: false,
      ignoreOffer: false,
      senders: {},
      streams: new Map(),
      speaking: false,
      info: {
        id: peerId,
        userId: "",
        name: "…",
        muted: false,
        deafened: false,
        video: false,
        screen: false,
        cameraStream: null,
        screenStream: null,
        transmit: EVERYTHING,
      },
    };
    this.links.set(peerId, link);
    if (!pc) return link;
    const audio = this.microphone?.getAudioTracks()[0];
    if (audio && this.microphone) pc.addTrack(audio, this.microphone);
    else pc.addTransceiver("audio", { direction: "recvonly" });
    this.attachShare(link, "camera");
    this.attachShare(link, "screen");
    pc.onnegotiationneeded = async () => {
      try {
        link.makingOffer = true;
        await pc.setLocalDescription();
        this.send({ type: "signal", to: peerId, data: { description: pc.localDescription } });
      } catch {
        // A newer negotiation replaces this one.
      } finally {
        link.makingOffer = false;
      }
    };
    pc.onicecandidate = ({ candidate }) => {
      if (candidate)
        this.send({ type: "signal", to: peerId, data: { candidate: candidate.toJSON() } });
    };
    pc.ontrack = ({ track, streams }) => {
      const stream = streams[0] ?? new MediaStream([track]);
      link.streams.set(stream.id, stream);
      stream.onremovetrack = () => {
        if (!stream.getTracks().length) link.streams.delete(stream.id);
        this.publishPeers();
      };
      this.publishPeers();
    };
    pc.onconnectionstatechange = () => {
      if (pc.connectionState === "failed") pc.restartIce();
      if (pc.connectionState === "connected") this.tuneShares();
      this.publishPeers();
    };
    return link;
  }

  private async receiveSignal(from: string, data: Signal) {
    if (!from || from === this.state.selfId) return;
    // A signal can arrive before the participant list that names its sender.
    const link = this.links.get(from) ?? this.createLink(from);
    const { pc } = link;
    if (!pc) return;
    try {
      if (data.description) {
        const description = data.description;
        const collision =
          description.type === "offer" && (link.makingOffer || pc.signalingState !== "stable");
        link.ignoreOffer = !link.polite && collision;
        if (link.ignoreOffer) return;
        await pc.setRemoteDescription(
          this.state.screen && description.sdp
            ? {
                ...description,
                sdp: withStartBitrate(description.sdp, shareBitrate(this.links.size) / 2_000),
              }
            : description,
        );
        if (description.type === "offer") {
          await pc.setLocalDescription();
          this.send({ type: "signal", to: from, data: { description: pc.localDescription } });
        }
        // Some browsers only accept sending limits once both sides agreed.
        this.tuneShares();
      } else if (data.candidate) {
        try {
          await pc.addIceCandidate(data.candidate);
        } catch (error) {
          if (!link.ignoreOffer) throw error;
        }
      }
    } catch {
      // A broken negotiation recovers on the next offer or ICE restart.
    }
  }

  private publishPeers() {
    const peers = [...this.links.values()]
      .map((link): CallPeer => {
        const { info } = link;
        const { microphone, camera, screen } = this.streamsOf(link);
        if (microphone) this.meter(microphone);
        return {
          ...info,
          audio: microphone,
          camera: info.video ? camera : undefined,
          screenShare: info.screen ? screen : undefined,
          speaking: link.speaking && !info.muted,
          connection: link.pc?.connectionState ?? this.mediaState(info.id),
        };
      })
      .sort((a, b) => a.name.localeCompare(b.name));
    this.set({ peers });
  }

  private mediaState(id: string): RTCPeerConnectionState {
    return this.media?.connected(id) ? "connected" : "connecting";
  }

  private closeLinks() {
    for (const link of this.links.values()) link.pc?.close();
    this.links.clear();
    this.media?.close();
    this.media = undefined;
  }

  private meter(stream: MediaStream) {
    if (!this.audioContext || this.meters.has(stream)) return;
    const analyser = this.audioContext.createAnalyser();
    analyser.fftSize = 512;
    this.audioContext.createMediaStreamSource(stream).connect(analyser);
    this.meters.set(stream, analyser);
  }

  // A participant's mic level from 0 to 1, on a decibel scale so quiet
  // speech still moves the meter.
  level(id: string) {
    const rms = this.levels.get(id) ?? 0;
    if (rms <= 0) return 0;
    const db = 20 * Math.log10(rms);
    return Math.min(1, Math.max(0, (db + 55) / 45));
  }

  // Ten times a second, works out who is talking from audio levels. The
  // level is smoothed and held, so the ring changes calmly.
  private startMeters() {
    if (this.microphone) this.meter(this.microphone);
    const samples = new Float32Array(512);
    const level = (analyser: AnalyserNode | undefined) => {
      if (!analyser) return 0;
      analyser.getFloatTimeDomainData(samples);
      let sum = 0;
      for (const sample of samples) sum += sample * sample;
      return Math.sqrt(sum / samples.length);
    };
    const smoothed = new Map<string, number>();
    const lastLoud = new Map<string, number>();
    const talking = (key: string, analyser: AnalyserNode | undefined, now: number) => {
      const value = 0.6 * (smoothed.get(key) ?? 0) + 0.4 * level(analyser);
      smoothed.set(key, value);
      this.levels.set(key, value);
      if (value > SPEAKING_LEVEL) lastLoud.set(key, now);
      return now - (lastLoud.get(key) ?? -Infinity) < SPEAKING_HOLD_MS;
    };
    this.meterTimer = setInterval(() => {
      let changed = false;
      const now = performance.now();
      const mine = talking(
        "self",
        this.microphone ? this.meters.get(this.microphone) : undefined,
        now,
      );
      const self = !this.state.muted && mine;
      for (const [id, link] of this.links) {
        const audio = this.streamsOf(link).microphone;
        const speaking = talking(id, audio ? this.meters.get(audio) : undefined, now);
        if (speaking !== link.speaking) {
          link.speaking = speaking;
          changed = true;
        }
      }
      if (self !== this.state.speaking) this.set({ speaking: self });
      if (changed) this.publishPeers();
    }, 100);
  }
}

// Says which of the usual camera failures happened.
function cameraProblem(error: unknown, appName: string) {
  const name = error instanceof DOMException ? error.name : "";
  if (name === "NotFoundError" || name === "OverconstrainedError")
    return "No camera found on this device.";
  if (name === "NotAllowedError" || name === "SecurityError") {
    return "The browser or your system blocked the camera. Allow it in the site permissions next to the address bar or in your system's privacy settings, then try again.";
  }
  if (name === "NotReadableError" || name === "AbortError") {
    return "The camera is busy. Close other apps or tabs using it, then try again.";
  }
  return `${appName} couldn’t start your camera.`;
}

async function tuneSender(sender: RTCRtpSender | undefined, bitrate: number, mode?: ShareMode) {
  const parameters = sender?.getParameters();
  if (!sender || !parameters?.encodings?.length) return;
  for (const encoding of parameters.encodings) {
    encoding.maxBitrate = bitrate;
    if (mode) encoding.maxFramerate = mode === "motion" ? 60 : 30;
  }
  if (mode)
    parameters.degradationPreference =
      mode === "motion" ? "maintain-framerate" : "maintain-resolution";
  try {
    await sender.setParameters(parameters);
  } catch {
    // The share still works, at the browser's own limits.
  }
}

// Stops every track of a stream, releasing the microphone or camera.
function stopTracks(stream: MediaStream | null | undefined) {
  for (const track of stream?.getTracks() ?? []) track.stop();
}
