import { useDemoStream } from "./hooks/useDemoStream";

export default function App() {
  const { state, status, isMock, apiBase } = useDemoStream();

  return (
    <main className="min-h-screen bg-slate-950 text-slate-100 p-8">
      <div className="mx-auto max-w-5xl space-y-6">
        <header className="flex flex-wrap items-center justify-between gap-4 border-b border-slate-800 pb-4">
          <div>
            <h1 className="text-2xl font-bold tracking-tight">
              Agora Physical AI — Demo Dashboard
            </h1>
            <p className="text-sm text-slate-400">
              {isMock
                ? "Mock SSE replay (?mock=1)"
                : `Live stream: ${apiBase}/api/v1/demo/stream`}
            </p>
          </div>
          <div className="flex items-center gap-3">
            <span className="rounded-full bg-slate-800 px-3 py-1 text-xs font-medium uppercase tracking-wide">
              Stream: {status}
            </span>
            <span
              className={`rounded-full px-3 py-1 text-xs font-medium uppercase tracking-wide ${
                state.online
                  ? "bg-emerald-900/60 text-emerald-300"
                  : "bg-rose-900/60 text-rose-300"
              }`}
            >
              {state.online ? "Device Online" : "Device Offline"}
            </span>
          </div>
        </header>

        <section className="grid gap-4 md:grid-cols-3">
          <div className="rounded-xl border border-slate-800 bg-slate-900 p-4">
            <div className="text-xs uppercase text-slate-400">Distance</div>
            <div className="mt-1 text-3xl font-semibold">
              {state.distanceCm < 0 ? "No echo" : `${state.distanceCm} cm`}
            </div>
            <div className="mt-1 text-sm text-slate-300">Zone: {state.zone}</div>
          </div>

          <div className="rounded-xl border border-slate-800 bg-slate-900 p-4">
            <div className="text-xs uppercase text-slate-400">Device &amp; Agent</div>
            <div className="mt-1 text-xl font-semibold">{state.deviceState}</div>
            <div className="mt-1 text-sm text-slate-300">Agent: {state.agent}</div>
          </div>

          <div className="rounded-xl border border-slate-800 bg-slate-900 p-4">
            <div className="text-xs uppercase text-slate-400">Latest Capture</div>
            {state.lastCapture ? (
              <div className="mt-1 space-y-1 text-sm">
                <div className="font-semibold">
                  {state.lastCapture.is_safe ? "SAFE" : "HAZARD"} —{" "}
                  {state.lastCapture.hazard_type}
                </div>
                <p className="text-slate-300">{state.lastCapture.spoken_summary}</p>
              </div>
            ) : (
              <div className="mt-1 text-sm text-slate-500">No capture yet</div>
            )}
          </div>
        </section>

        <section className="grid gap-4 md:grid-cols-2">
          <div className="rounded-xl border border-slate-800 bg-slate-900 p-4">
            <h2 className="text-sm font-semibold uppercase tracking-wide text-slate-400">
              Transcript
            </h2>
            <ul className="mt-3 space-y-2 text-sm">
              {state.transcript.length === 0 ? (
                <li className="text-slate-500">Waiting for transcript events…</li>
              ) : (
                state.transcript.map((item, idx) => (
                  <li
                    key={`${item.capture_id}-${item.role}-${idx}`}
                    className="rounded-lg bg-slate-800/70 px-3 py-2"
                  >
                    <span className="font-semibold uppercase text-sky-400">
                      {item.role}:
                    </span>{" "}
                    <span>{item.text}</span>
                  </li>
                ))
              )}
            </ul>
          </div>

          <div className="rounded-xl border border-slate-800 bg-slate-900 p-4">
            <h2 className="text-sm font-semibold uppercase tracking-wide text-slate-400">
              Recent Events
            </h2>
            <ul className="mt-3 space-y-2 text-sm">
              {state.events.length === 0 ? (
                <li className="text-slate-500">No events yet…</li>
              ) : (
                state.events.map((ev, idx) => (
                  <li
                    key={`${ev.ts_ms}-${ev.name}-${idx}`}
                    className="flex justify-between rounded-lg bg-slate-800/70 px-3 py-2"
                  >
                    <span>{ev.name}</span>
                    <span className="text-slate-400">{ev.ts_ms} ms</span>
                  </li>
                ))
              )}
            </ul>
          </div>
        </section>
      </div>
    </main>
  );
}
