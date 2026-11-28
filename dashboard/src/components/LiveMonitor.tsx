import { useEffect, useState } from "react";

import {
  buildCaptureImageUrl,
  computeSafetyBadge,
  distanceFillPercent,
  formatDirectionArrow,
  mockCaptureSvgDataUrl,
  zoneBarClasses,
} from "../lib/monitor";
import type { ConnectionStatus, DemoStreamState } from "../types/stream";

export interface LiveMonitorProps {
  state: DemoStreamState;
  status: ConnectionStatus;
  isMock: boolean;
  apiBase: string;
  demoKey: string;
}

const AGENT_CHIP_CLASSES: Record<string, string> = {
  none: "bg-slate-800 text-slate-300 border-slate-700",
  listening: "bg-sky-900/70 text-sky-200 border-sky-500",
  thinking: "bg-amber-900/70 text-amber-200 border-amber-500",
  speaking: "bg-emerald-900/70 text-emerald-200 border-emerald-500",
};

export function LiveMonitor({
  state,
  status,
  isMock,
  apiBase,
  demoKey,
}: LiveMonitorProps) {
  const [imageFailed, setImageFailed] = useState(false);

  useEffect(() => {
    setImageFailed(false);
  }, [state.lastCapture?.capture_id]);

  const badge = computeSafetyBadge(state.lastCapture, state.zone);
  const badgeClasses =
    badge === "SAFE"
      ? "border-emerald-400 bg-emerald-600 text-white"
      : "border-rose-400 bg-rose-600 text-white";

  const fillPct = distanceFillPercent(state.distanceCm);
  const direction = state.lastCapture
    ? formatDirectionArrow(state.lastCapture.suggested_direction)
    : null;

  const captureSrc = state.lastCapture
    ? isMock || imageFailed
      ? mockCaptureSvgDataUrl(state.lastCapture)
      : buildCaptureImageUrl(state.lastCapture.image_url, apiBase, demoKey)
    : null;

  return (
    <section className="space-y-6">
      {!state.online && (
        <div
          role="alert"
          className="rounded-2xl border-2 border-rose-500 bg-rose-950/90 px-6 py-4 text-[24px] font-bold text-rose-100"
        >
          DEVICE OFFLINE
          {state.offlineReason ? ` — ${state.offlineReason}` : ""}
        </div>
      )}

      <div className="grid gap-6 lg:grid-cols-12">
        <div
          className={`flex flex-col justify-center rounded-2xl border-4 px-8 py-6 lg:col-span-5 ${badgeClasses}`}
        >
          <span className="text-[24px] font-semibold uppercase tracking-widest opacity-90">
            Path Status
          </span>
          <div
            data-testid="safety-badge"
            className="mt-2 text-[96px] font-black leading-none tracking-tight"
          >
            {badge}
          </div>
        </div>

        <div className="flex flex-col justify-between rounded-2xl border border-slate-800 bg-slate-900 p-6 lg:col-span-7">
          <div className="flex flex-wrap items-center justify-between gap-4">
            <span className="text-[24px] font-semibold uppercase tracking-wide text-slate-400">
              Ultrasonic Distance
            </span>
            <span className="text-[36px] font-extrabold tabular-nums text-white">
              {state.distanceCm < 0 ? "No echo" : `${state.distanceCm} cm`}
            </span>
          </div>

          <div className="mt-4 h-10 w-full overflow-hidden rounded-full bg-slate-800">
            <div
              className={`h-full transition-all duration-150 ${zoneBarClasses(
                state.zone
              )}`}
              style={{ width: `${fillPct}%` }}
            />
          </div>

          <div className="mt-4 flex flex-wrap items-center gap-3 text-[24px]">
            <span className="rounded-xl border border-slate-700 bg-slate-800 px-4 py-1.5 font-semibold uppercase">
              Zone: {state.zone}
            </span>
            <span className="rounded-xl border border-slate-700 bg-slate-800 px-4 py-1.5 font-semibold uppercase">
              State: {state.deviceState}
            </span>
            <span
              className={`rounded-xl border px-4 py-1.5 font-semibold uppercase ${
                AGENT_CHIP_CLASSES[state.agent] ?? AGENT_CHIP_CLASSES.none
              }`}
            >
              Agent: {state.agent}
            </span>
            <span className="rounded-xl border border-slate-700 bg-slate-800 px-4 py-1.5 font-semibold uppercase text-slate-300">
              {status}
            </span>
          </div>
        </div>
      </div>

      <div className="rounded-2xl border border-slate-800 bg-slate-900 p-6">
        <h2 className="text-[24px] font-bold uppercase tracking-wide text-slate-400">
          Latest Capture
        </h2>

        {state.lastCapture && captureSrc ? (
          <div className="mt-4 grid gap-6 md:grid-cols-12">
            <div className="overflow-hidden rounded-xl border border-slate-800 bg-slate-950 md:col-span-6">
              <img
                src={captureSrc}
                alt={`Latest capture: ${state.lastCapture.hazard_type}`}
                onError={() => setImageFailed(true)}
                className="h-72 w-full object-cover"
              />
            </div>

            <div className="flex flex-col justify-between space-y-4 md:col-span-6">
              <div className="grid grid-cols-2 gap-4 text-[24px]">
                <div className="rounded-xl bg-slate-800/80 p-4">
                  <div className="text-[24px] uppercase text-slate-400">Hazard</div>
                  <div className="mt-1 text-[28px] font-bold text-white">
                    {state.lastCapture.hazard_type}
                  </div>
                </div>
                <div className="rounded-xl bg-slate-800/80 p-4">
                  <div className="text-[24px] uppercase text-slate-400">
                    Direction
                  </div>
                  <div className="mt-1 text-[28px] font-bold text-amber-300">
                    {direction?.arrow} {direction?.label}
                  </div>
                </div>
                <div className="rounded-xl bg-slate-800/80 p-4">
                  <div className="text-[24px] uppercase text-slate-400">
                    Capture Dist
                  </div>
                  <div className="mt-1 text-[28px] font-bold tabular-nums text-white">
                    {state.lastCapture.distance_cm < 0
                      ? "No echo"
                      : `${state.lastCapture.distance_cm} cm`}
                  </div>
                </div>
                <div className="rounded-xl bg-slate-800/80 p-4">
                  <div className="text-[24px] uppercase text-slate-400">
                    Latency
                  </div>
                  <div className="mt-1 text-[28px] font-bold tabular-nums text-white">
                    {state.lastCapture.latency_ms} ms
                  </div>
                </div>
              </div>

              <p className="rounded-xl bg-slate-800/60 p-4 text-[24px] leading-snug text-slate-100">
                {state.lastCapture.spoken_summary}
              </p>
            </div>
          </div>
        ) : (
          <p className="mt-4 text-[24px] text-slate-400">
            Waiting for first Tier 2 camera capture…
          </p>
        )}
      </div>

      <div className="rounded-2xl border border-slate-800 bg-slate-900 p-6">
        <h2 className="text-[24px] font-bold uppercase tracking-wide text-slate-400">
          Event Ticker
        </h2>
        <div className="mt-3 flex flex-wrap gap-3 text-[24px]">
          {state.events.length === 0 ? (
            <span className="text-slate-500">No device events yet…</span>
          ) : (
            state.events
              .slice(-6)
              .reverse()
              .map((ev, idx) => (
                <span
                  key={`${ev.ts_ms}-${ev.name}-${idx}`}
                  className="rounded-xl border border-slate-700 bg-slate-800 px-4 py-2 font-mono text-sky-300"
                >
                  {ev.name} ({ev.ts_ms} ms)
                </span>
              ))
          )}
        </div>
      </div>
    </section>
  );
}
