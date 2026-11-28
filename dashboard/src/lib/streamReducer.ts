import type {
  CaptureEventPayload,
  DemoStreamState,
  DeviceEventPayload,
  DeviceStatusPayload,
  SnapshotEventPayload,
  StreamEventType,
  TelemetryEventPayload,
  TranscriptEntry,
} from "../types/stream";

export const MAX_TRANSCRIPT_ENTRIES = 50;
export const MAX_EVENT_TICKER = 20;

export const INITIAL_STREAM_STATE: DemoStreamState = {
  sessionId: null,
  deviceId: null,
  online: false,
  offlineReason: null,
  distanceCm: -1,
  zone: "clear",
  deviceState: "IDLE",
  agent: "none",
  rssi: null,
  lastCapture: null,
  transcript: [],
  events: [],
};

export function buildStreamUrl(
  apiBase: string,
  demoKey: string,
  deviceId?: string
): string {
  const trimmedBase = apiBase.replace(/\/+$/, "");
  const params = new URLSearchParams();
  if (demoKey) {
    params.set("key", demoKey);
  }
  if (deviceId) {
    params.set("device_id", deviceId);
  }
  const query = params.toString();
  return `${trimmedBase}/api/v1/demo/stream${query ? `?${query}` : ""}`;
}

function mergeTranscript(
  existing: TranscriptEntry[],
  incoming: TranscriptEntry
): TranscriptEntry[] {
  const next = [...existing];
  const pendingIdx = next.findIndex(
    (item) =>
      !item.final &&
      item.capture_id === incoming.capture_id &&
      item.role === incoming.role
  );

  if (pendingIdx !== -1) {
    next[pendingIdx] = incoming;
  } else {
    next.push(incoming);
  }

  return next.slice(-MAX_TRANSCRIPT_ENTRIES);
}

export function applyStreamEvent(
  state: DemoStreamState,
  eventType: StreamEventType,
  payload: unknown
): DemoStreamState {
  switch (eventType) {
    case "snapshot": {
      const snap = payload as SnapshotEventPayload;
      return {
        ...state,
        sessionId: snap.session_id,
        deviceId: snap.device_id,
        online: snap.online,
        offlineReason: snap.online ? null : state.offlineReason,
        distanceCm: snap.distance_cm,
        zone: snap.zone,
        deviceState: snap.state,
        agent: snap.agent,
        lastCapture: snap.last_capture,
        transcript: (snap.transcript ?? []).slice(-MAX_TRANSCRIPT_ENTRIES),
      };
    }
    case "telemetry": {
      const tel = payload as TelemetryEventPayload;
      return {
        ...state,
        online: true,
        offlineReason: null,
        distanceCm: tel.distance_cm,
        zone: tel.zone,
        deviceState: tel.state,
        agent: tel.agent,
        rssi: tel.rssi,
      };
    }
    case "event": {
      const ev = payload as DeviceEventPayload;
      return {
        ...state,
        events: [...state.events, ev].slice(-MAX_EVENT_TICKER),
      };
    }
    case "capture": {
      const cap = payload as CaptureEventPayload;
      return {
        ...state,
        lastCapture: cap,
      };
    }
    case "transcript": {
      const entry = payload as TranscriptEntry;
      return {
        ...state,
        transcript: mergeTranscript(state.transcript, entry),
      };
    }
    case "device": {
      const dev = payload as DeviceStatusPayload;
      return {
        ...state,
        online: dev.online,
        offlineReason: dev.online ? null : dev.reason,
      };
    }
    default:
      return state;
  }
}
