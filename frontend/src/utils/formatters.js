export const SEVERITIES = [
  "CRITICAL",
  "ERROR",
  "WARN",
  "NOTICE",
  "INFO",
  "DEBUG",
  "UNKNOWN",
];

export const EVENT_TYPES = [
  "SSH_REPEATED_FAILURE",
  "SSH_LOGIN_FAILURE",
  "SSH_INVALID_USER",
  "SSH_LOGIN_SUCCESS",
  "SSH_DISCONNECT",
  "SUDO_FAILURE",
  "SUDO_COMMAND",
  "AUTH_FAILURE",
  "SERVICE_FAILURE",
  "SERVICE_START",
  "SERVICE_STOP",
  "SYSTEM_EVENT",
  "UNRECOGNIZED",
  "MALFORMED",
];

export const SEVERITY_META = {
  CRITICAL: { color: "#f43f5e", bg: "rgba(244, 63, 94, 0.16)", border: "rgba(244, 63, 94, 0.4)" },
  ERROR: { color: "#fb7185", bg: "rgba(251, 113, 133, 0.14)", border: "rgba(251, 113, 133, 0.35)" },
  WARN: { color: "#fbbf24", bg: "rgba(245, 158, 11, 0.14)", border: "rgba(245, 158, 11, 0.35)" },
  NOTICE: { color: "#38bdf8", bg: "rgba(56, 189, 248, 0.14)", border: "rgba(56, 189, 248, 0.35)" },
  INFO: { color: "#34d399", bg: "rgba(16, 185, 129, 0.14)", border: "rgba(16, 185, 129, 0.35)" },
  DEBUG: { color: "#94a3b8", bg: "rgba(100, 116, 139, 0.14)", border: "rgba(100, 116, 139, 0.35)" },
  UNKNOWN: { color: "#cbd5e1", bg: "rgba(148, 163, 184, 0.12)", border: "rgba(148, 163, 184, 0.25)" },
};

export const JOB_STATUS_META = {
  PENDING: { color: "#fbbf24", bg: "rgba(245, 158, 11, 0.14)", border: "rgba(245, 158, 11, 0.35)" },
  PROCESSING: { color: "#38bdf8", bg: "rgba(56, 189, 248, 0.14)", border: "rgba(56, 189, 248, 0.35)" },
  COMPLETED: { color: "#34d399", bg: "rgba(16, 185, 129, 0.14)", border: "rgba(16, 185, 129, 0.35)" },
  FAILED: { color: "#f43f5e", bg: "rgba(244, 63, 94, 0.16)", border: "rgba(244, 63, 94, 0.4)" },
};

export function formatNumber(n) {
  return new Intl.NumberFormat().format(Number(n || 0));
}

export function formatBytes(bytes) {
  const num = Number(bytes || 0);
  if (num < 1024) return `${num} B`;
  if (num < 1024 * 1024) return `${(num / 1024).toFixed(1)} KB`;
  return `${(num / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatDuration(seconds) {
  const s = Math.max(0, Math.floor(Number(seconds || 0)));
  if (s < 60) return `${s}s`;
  const m = Math.floor(s / 60);
  if (m < 60) return `${m}m ${s % 60}s`;
  const h = Math.floor(m / 60);
  return `${h}h ${m % 60}m`;
}

export function formatLogTimestamp(rec) {
  if (rec.timestampIso) {
    return { text: rec.timestampIso, yearless: false };
  }
  if (rec.timestampRaw) {
    return { text: rec.timestampRaw, yearless: true };
  }
  return { text: "—", yearless: false };
}
