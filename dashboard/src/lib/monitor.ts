import type { CaptureEventPayload, Zone } from "../types/stream";

export type SafetyBadgeState = "SAFE" | "HAZARD";

const DIRECTION_ARROWS: Record<string, { arrow: string; label: string }> = {
  forward: { arrow: "↑", label: "Forward" },
  slight_left: { arrow: "↖", label: "Slight Left" },
  left: { arrow: "←", label: "Left" },
  slight_right: { arrow: "↗", label: "Slight Right" },
  right: { arrow: "→", label: "Right" },
  stop: { arrow: "■", label: "Stop" },
  turn_around: { arrow: "↺", label: "Turn Around" },
};

/**
 * CONTRACTS.md §4.5 badge rule:
 * Show SAFE when last_capture.is_safe is true, otherwise HAZARD.
 * While zone is critical, the badge is forced to HAZARD.
 */
export function computeSafetyBadge(
  lastCapture: CaptureEventPayload | null,
  zone: Zone
): SafetyBadgeState {
  if (zone === "critical") {
    return "HAZARD";
  }
  if (lastCapture && lastCapture.is_safe) {
    return "SAFE";
  }
  return "HAZARD";
}

export function formatDirectionArrow(direction: string): {
  arrow: string;
  label: string;
} {
  return DIRECTION_ARROWS[direction] ?? { arrow: "•", label: direction };
}

export function buildCaptureImageUrl(
  imageUrl: string,
  apiBase: string,
  demoKey: string
): string {
  const base = apiBase.replace(/\/+$/, "");
  const path = imageUrl.startsWith("/") ? imageUrl : `/${imageUrl}`;
  const full = imageUrl.startsWith("http") ? imageUrl : `${base}${path}`;
  if (!demoKey) {
    return full;
  }
  const sep = full.includes("?") ? "&" : "?";
  return `${full}${sep}key=${encodeURIComponent(demoKey)}`;
}

export function distanceFillPercent(distanceCm: number, maxCm = 300): number {
  if (distanceCm < 0) {
    return 0;
  }
  const clamped = Math.max(0, Math.min(distanceCm, maxCm));
  return Math.round((clamped / maxCm) * 100);
}

export function zoneBarClasses(zone: Zone): string {
  switch (zone) {
    case "critical":
      return "bg-rose-500";
    case "hazard":
      return "bg-amber-400";
    case "clear":
    default:
      return "bg-emerald-400";
  }
}

export function mockCaptureSvgDataUrl(capture: CaptureEventPayload): string {
  const accent = capture.is_safe ? "#34d399" : "#f59e0b";
  const statusText = capture.is_safe ? "PATH CLEAR" : capture.hazard_type.toUpperCase();
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="640" height="480" viewBox="0 0 640 480">
    <rect width="640" height="480" fill="#0f172a"/>
    <rect x="24" y="24" width="592" height="432" rx="16" fill="none" stroke="${accent}" stroke-width="6"/>
    <text x="48" y="88" fill="#94a3b8" font-family="sans-serif" font-size="24">SIMULATED CAMERA FRAME</text>
    <text x="48" y="210" fill="${accent}" font-family="sans-serif" font-size="44" font-weight="bold">${statusText}</text>
    <text x="48" y="276" fill="#e2e8f0" font-family="sans-serif" font-size="28">Distance: ${capture.distance_cm} cm | Dir: ${capture.suggested_direction}</text>
    <text x="48" y="340" fill="#cbd5e1" font-family="sans-serif" font-size="22">${capture.capture_id}</text>
  </svg>`;
  return `data:image/svg+xml;charset=utf-8,${encodeURIComponent(svg)}`;
}
