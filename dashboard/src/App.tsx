import { LiveMonitor } from "./components/LiveMonitor";
import { TranscriptPanel } from "./components/TranscriptPanel";
import { useDemoStream } from "./hooks/useDemoStream";

export default function App() {
  const { state, status, isMock, apiBase, demoKey } = useDemoStream();

  return (
    <main className="min-h-screen bg-slate-950 p-6 text-[24px] text-slate-100 lg:p-8">
      <div className="mx-auto max-w-[1800px] space-y-6">
        <header className="flex flex-wrap items-center justify-between gap-4 border-b border-slate-800 pb-4">
          <h1 className="text-[32px] font-extrabold tracking-tight text-white">
            Agora Physical AI — Mobility Monitor
          </h1>
          <div className="flex items-center gap-3 text-[24px]">
            <span className="rounded-full bg-slate-800 px-4 py-1 font-semibold uppercase">
              {isMock ? "Mock Replay" : "Live SSE"}
            </span>
            <span
              className={`rounded-full px-4 py-1 font-semibold uppercase ${
                state.online
                  ? "bg-emerald-900/70 text-emerald-200"
                  : "bg-rose-900/70 text-rose-200"
              }`}
            >
              {state.online ? "Online" : "Offline"}
            </span>
          </div>
        </header>

        <div className="grid gap-6 lg:grid-cols-12">
          <div className="lg:col-span-8">
            <LiveMonitor
              state={state}
              status={status}
              isMock={isMock}
              apiBase={apiBase}
              demoKey={demoKey}
            />
          </div>
          <div className="lg:col-span-4">
            <TranscriptPanel entries={state.transcript} />
          </div>
        </div>
      </div>
    </main>
  );
}
