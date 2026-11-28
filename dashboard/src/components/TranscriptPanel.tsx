import { useEffect, useRef } from "react";

import { groupTranscriptByCapture } from "../lib/transcript";
import type { TranscriptEntry } from "../types/stream";

export interface TranscriptPanelProps {
  entries: TranscriptEntry[];
}

export function TranscriptPanel({ entries }: TranscriptPanelProps) {
  const scrollRef = useRef<HTMLDivElement | null>(null);
  const groups = groupTranscriptByCapture(entries);

  useEffect(() => {
    const el = scrollRef.current;
    if (el) {
      el.scrollTop = el.scrollHeight;
    }
  }, [entries]);

  return (
    <aside className="flex h-full flex-col rounded-2xl border border-slate-800 bg-slate-900 p-6">
      <div className="flex items-center justify-between border-b border-slate-800 pb-4">
        <h2 className="text-[28px] font-bold uppercase tracking-wide text-slate-200">
          AI Transcript
        </h2>
        <span className="rounded-lg bg-slate-800 px-3 py-1 text-[24px] font-semibold tabular-nums text-slate-300">
          {Math.min(entries.length, 50)}
        </span>
      </div>

      <div
        ref={scrollRef}
        aria-live="polite"
        className="mt-4 flex-1 space-y-6 overflow-y-auto pr-2 lg:max-h-[760px]"
      >
        {groups.length === 0 ? (
          <p className="text-[24px] text-slate-400">
            Waiting for voice transcript…
          </p>
        ) : (
          groups.map((group) => (
            <div
              key={group.captureId}
              className="space-y-3 rounded-xl border border-slate-800 bg-slate-950/60 p-4"
            >
              <div className="text-[24px] font-mono font-semibold text-slate-400">
                {group.captureId.slice(0, 14)}…
              </div>

              <div className="space-y-3">
                {group.entries.map((item, idx) => {
                  const isAssistant = item.role === "assistant";
                  return (
                    <div
                      key={`${item.capture_id}-${item.role}-${item.ts}-${idx}`}
                      className={`rounded-xl px-4 py-3 text-[24px] leading-snug ${
                        isAssistant
                          ? "border border-sky-700/60 bg-sky-950/60 text-sky-100"
                          : "border border-slate-700 bg-slate-800 text-slate-100"
                      }`}
                    >
                      <div className="mb-1 flex items-center justify-between text-[24px] font-bold uppercase">
                        <span
                          className={
                            isAssistant ? "text-sky-300" : "text-amber-300"
                          }
                        >
                          {isAssistant ? "Guide" : "User"}
                        </span>
                        {!item.final && (
                          <span className="text-[24px] font-medium italic text-slate-400">
                            live…
                          </span>
                        )}
                      </div>
                      <p className={item.final ? "" : "italic opacity-85"}>
                        {item.text}
                      </p>
                    </div>
                  );
                })}
              </div>
            </div>
          ))
        )}
      </div>
    </aside>
  );
}
