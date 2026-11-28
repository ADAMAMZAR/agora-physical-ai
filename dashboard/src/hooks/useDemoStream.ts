import { useEffect, useState } from "react";

import mockEvents from "../mock/events.json";
import {
  applyStreamEvent,
  buildStreamUrl,
  INITIAL_STREAM_STATE,
} from "../lib/streamReducer";
import type {
  ConnectionStatus,
  DemoStreamState,
  MockStreamStep,
  StreamEventType,
} from "../types/stream";

export interface UseDemoStreamOptions {
  apiBase?: string;
  demoKey?: string;
  deviceId?: string;
  mock?: boolean;
}

export interface UseDemoStreamResult {
  state: DemoStreamState;
  status: ConnectionStatus;
  isMock: boolean;
  apiBase: string;
  demoKey: string;
}

const STREAM_EVENT_TYPES: StreamEventType[] = [
  "snapshot",
  "telemetry",
  "event",
  "capture",
  "transcript",
  "device",
];

function isMockQueryEnabled(): boolean {
  if (typeof window === "undefined") {
    return false;
  }
  return new URLSearchParams(window.location.search).get("mock") === "1";
}

export function useDemoStream(
  options: UseDemoStreamOptions = {}
): UseDemoStreamResult {
  const apiBase =
    options.apiBase ??
    import.meta.env.VITE_API_BASE ??
    "http://localhost:8000";
  const demoKey = options.demoKey ?? import.meta.env.VITE_DEMO_KEY ?? "";
  const isMock = options.mock ?? isMockQueryEnabled();

  const [state, setState] = useState<DemoStreamState>(INITIAL_STREAM_STATE);
  const [status, setStatus] = useState<ConnectionStatus>(
    isMock ? "mock" : "connecting"
  );

  useEffect(() => {
    let cancelled = false;

    if (isMock) {
      setStatus("mock");
      setState(INITIAL_STREAM_STATE);
      const timers: number[] = [];
      let elapsedMs = 0;

      for (const step of mockEvents as MockStreamStep[]) {
        elapsedMs += step.delayMs;
        const timerId = window.setTimeout(() => {
          if (!cancelled) {
            setState((prev) => applyStreamEvent(prev, step.event, step.data));
          }
        }, elapsedMs);
        timers.push(timerId);
      }

      return () => {
        cancelled = true;
        timers.forEach((id) => window.clearTimeout(id));
      };
    }

    let source: EventSource | null = null;
    let reconnectTimer: number | null = null;
    let backoffMs = 1000;

    const connect = () => {
      if (cancelled) {
        return;
      }
      setStatus((prev) => (prev === "connected" ? "reconnecting" : "connecting"));
      const url = buildStreamUrl(apiBase, demoKey, options.deviceId);
      source = new EventSource(url);

      source.onopen = () => {
        if (!cancelled) {
          backoffMs = 1000;
          setStatus("connected");
        }
      };

      for (const eventType of STREAM_EVENT_TYPES) {
        source.addEventListener(eventType, (msg: MessageEvent<string>) => {
          if (cancelled) {
            return;
          }
          try {
            const parsed = JSON.parse(msg.data);
            setState((prev) => applyStreamEvent(prev, eventType, parsed));
          } catch {
            // Ignore malformed SSE JSON payload rather than crashing stream.
          }
        });
      }

      source.onerror = () => {
        if (cancelled) {
          return;
        }
        source?.close();
        source = null;
        setStatus("reconnecting");
        reconnectTimer = window.setTimeout(connect, backoffMs);
        backoffMs = Math.min(backoffMs * 2, 5000);
      };
    };

    connect();

    return () => {
      cancelled = true;
      if (reconnectTimer !== null) {
        window.clearTimeout(reconnectTimer);
      }
      source?.close();
    };
  }, [apiBase, demoKey, isMock, options.deviceId]);

  return { state, status, isMock, apiBase, demoKey };
}
