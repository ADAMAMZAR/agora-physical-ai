export type Zone = "clear" | "hazard" | "critical";
export type AgentState = "none" | "listening" | "thinking" | "speaking";

export interface CaptureEventPayload {
  capture_id: string;
  image_url: string;
  distance_cm: number;
  trigger: string;
  is_safe: boolean;
  hazard_type: string;
  suggested_direction: string;
  spoken_summary: string;
  latency_ms: number;
  created_at: string;
}

export interface TranscriptEntry {
  capture_id: string;
  role: "assistant" | "user";
  text: string;
  final: boolean;
  ts: string;
}

export interface SnapshotEventPayload {
  session_id: string | null;
  device_id: string | null;
  online: boolean;
  distance_cm: number;
  zone: Zone;
  state: string;
  agent: AgentState;
  last_capture: CaptureEventPayload | null;
  transcript: TranscriptEntry[];
}

export interface TelemetryEventPayload {
  ts_ms: number;
  distance_cm: number;
  zone: Zone;
  state: string;
  agent: AgentState;
  rssi: number | null;
}

export interface DeviceEventPayload {
  ts_ms: number;
  name: string;
}

export interface DeviceStatusPayload {
  online: boolean;
  reason: string;
}

export type StreamEventType =
  | "snapshot"
  | "telemetry"
  | "event"
  | "capture"
  | "transcript"
  | "device";

export interface MockStreamStep {
  delayMs: number;
  event: StreamEventType;
  data:
    | SnapshotEventPayload
    | TelemetryEventPayload
    | DeviceEventPayload
    | CaptureEventPayload
    | TranscriptEntry
    | DeviceStatusPayload;
}

export type ConnectionStatus = "connecting" | "connected" | "reconnecting" | "mock";

export interface DemoStreamState {
  sessionId: string | null;
  deviceId: string | null;
  online: boolean;
  offlineReason: string | null;
  distanceCm: number;
  zone: Zone;
  deviceState: string;
  agent: AgentState;
  rssi: number | null;
  lastCapture: CaptureEventPayload | null;
  transcript: TranscriptEntry[];
  events: DeviceEventPayload[];
}
