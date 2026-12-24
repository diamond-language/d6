import type { LocalTrack, RemoteTrack, Room, TrackPublishOptions } from "livekit-client";
import type { ShareMode } from "./screen";

// Audio and video through a media server: this browser sends each track once,
// and the server passes it to everyone else. The calls socket still says
// who is in the call; a participant's connection id there is their identity
// here.

export type MediaAccess = { url: string; token: string };
type Kind = "microphone" | "camera" | "screen";
export type RemoteStreams = Partial<Record<Kind, MediaStream>>;

const SCREEN_BITRATE = 8_000_000;

export class MediaServer {
  private room?: Room;
  private closed = false;
  private remote = new Map<string, RemoteStreams>();
  private published = new Map<MediaStreamTrack, Promise<LocalTrack | undefined>>();

  constructor(
    // Someone's streams changed.
    private onChange: () => void,
    // The connection is gone and the client gave up on it.
    private onLost: () => void,
  ) {}

  async connect(access: MediaAccess, iceServers: RTCIceServer[]) {
    // Loaded with the first call, so the rest of the app doesn't wait for it.
    const { Room, RoomEvent, Track } = await import("livekit-client");
    if (this.closed) return;
    const room = new Room({ dynacast: true, stopLocalTrackOnUnpublish: false });
    this.room = room;
    const kinds: Partial<Record<string, Kind>> = {
      [Track.Source.Microphone]: "microphone",
      [Track.Source.Camera]: "camera",
      [Track.Source.ScreenShare]: "screen",
      [Track.Source.ScreenShareAudio]: "screen",
    };
    room
      .on(RoomEvent.TrackSubscribed, (track: RemoteTrack, publication, person) => {
        const kind = kinds[publication.source];
        if (!kind) return;
        const streams = this.remote.get(person.identity) ?? {};
        const stream = streams[kind] ?? new MediaStream();
        stream.addTrack(track.mediaStreamTrack);
        this.remote.set(person.identity, { ...streams, [kind]: stream });
        this.onChange();
      })
      .on(RoomEvent.TrackUnsubscribed, (track: RemoteTrack, publication, person) => {
        const kind = kinds[publication.source];
        const stream = kind && this.remote.get(person.identity)?.[kind];
        if (!kind || !stream) return;
        stream.removeTrack(track.mediaStreamTrack);
        if (!stream.getTracks().length) {
          this.remote.set(person.identity, {
            ...this.remote.get(person.identity),
            [kind]: undefined,
          });
        }
        this.onChange();
      })
      .on(RoomEvent.ParticipantDisconnected, (person) => {
        this.remote.delete(person.identity);
        this.onChange();
      })
      .on(RoomEvent.Disconnected, () => {
        if (!this.closed) this.onLost();
      });
    await room.connect(
      access.url,
      access.token,
      iceServers.length ? { rtcConfig: { iceServers } } : {},
    );
    this.onChange();
  }

  streams(id: string): RemoteStreams {
    return this.remote.get(id) ?? {};
  }

  connected(id: string) {
    return !!this.room?.remoteParticipants.has(id);
  }

  async publish(kind: Kind, stream: MediaStream, mode: ShareMode) {
    const { Track, VideoPreset } = await import("livekit-client");
    const video = stream.getVideoTracks()[0];
    const audio = stream.getAudioTracks()[0];
    if (kind === "microphone" && audio) await this.send(audio, { source: Track.Source.Microphone });
    if (kind === "camera" && video) await this.send(video, { source: Track.Source.Camera });
    if (kind !== "screen") return;
    if (video) {
      await this.send(video, {
        source: Track.Source.ScreenShare,
        screenShareEncoding: {
          maxBitrate: SCREEN_BITRATE,
          maxFramerate: mode === "motion" ? 60 : 30,
        },
        // The smaller copy goes to viewers whose connection can't take the full one.
        screenShareSimulcastLayers: [new VideoPreset(1280, 720, 1_500_000, 30)],
        degradationPreference: degradation(mode),
      });
    }
    if (audio) {
      await this.send(audio, {
        source: Track.Source.ScreenShareAudio,
        audioPreset: { maxBitrate: 128_000 },
        forceStereo: true,
        dtx: false,
        red: false,
      });
    }
  }

  private async send(track: MediaStreamTrack, options: TrackPublishOptions) {
    const room = this.room;
    if (!room || this.closed || this.published.has(track)) return;
    const publishing = room.localParticipant
      .publishTrack(track, options)
      .then((publication) => publication.track);
    this.published.set(
      track,
      publishing.catch(() => undefined),
    );
    await publishing.catch(() => this.published.delete(track));
  }

  async unpublish(stream: MediaStream | undefined) {
    for (const track of stream?.getTracks() ?? []) {
      const publishing = this.published.get(track);
      this.published.delete(track);
      const local = await publishing;
      if (local) await this.room?.localParticipant.unpublishTrack(local, false);
    }
  }

  async setShareMode(stream: MediaStream, mode: ShareMode) {
    const track = stream.getVideoTracks()[0];
    const local = track && (await this.published.get(track));
    if (local instanceof (await import("livekit-client")).LocalVideoTrack) {
      await local.setDegradationPreference(degradation(mode));
    }
  }

  close() {
    this.closed = true;
    this.remote.clear();
    void this.room?.disconnect(false);
  }
}

function degradation(mode: ShareMode): RTCDegradationPreference {
  return mode === "motion" ? "maintain-framerate" : "maintain-resolution";
}
