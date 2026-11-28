import type { TranscriptEntry } from "../types/stream";

export const MAX_TRANSCRIPT_DISPLAY_ENTRIES = 50;

export interface TranscriptGroup {
  captureId: string;
  entries: TranscriptEntry[];
}

export function groupTranscriptByCapture(
  entries: TranscriptEntry[]
): TranscriptGroup[] {
  const recent = entries.slice(-MAX_TRANSCRIPT_DISPLAY_ENTRIES);
  const groups: TranscriptGroup[] = [];
  const byCapture = new Map<string, TranscriptGroup>();

  for (const entry of recent) {
    let group = byCapture.get(entry.capture_id);
    if (!group) {
      group = { captureId: entry.capture_id, entries: [] };
      byCapture.set(entry.capture_id, group);
      groups.push(group);
    }
    group.entries.push(entry);
  }

  return groups;
}
