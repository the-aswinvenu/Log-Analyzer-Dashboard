import React from "react";
import { AlertTriangle, FileWarning, Loader2 } from "lucide-react";
import { JOB_STATUS_META, SEVERITY_META } from "../utils/formatters";

export function SeverityBadge({ severity }) {
  const key = severity || "UNKNOWN";
  const style = SEVERITY_META[key] || SEVERITY_META.UNKNOWN;
  return (
    <span
      className="badge"
      style={{
        color: style.color,
        background: style.bg,
        borderColor: style.border,
      }}
    >
      {key}
    </span>
  );
}

export function JobStatusBadge({ status }) {
  const key = status || "PENDING";
  const style = JOB_STATUS_META[key] || JOB_STATUS_META.PENDING;
  return (
    <span
      className="badge"
      style={{
        color: style.color,
        background: style.bg,
        borderColor: style.border,
      }}
    >
      {key}
    </span>
  );
}

export function EventChip({ eventType }) {
  return <span className="badge badge-event">{eventType || "UNRECOGNIZED"}</span>;
}

export function ErrorBanner({ message, onDismiss }) {
  if (!message) return null;
  return (
    <div className="banner banner-error" role="alert">
      <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
        <AlertTriangle size={16} />
        <span>{message}</span>
      </div>
      {onDismiss && (
        <button className="btn btn-sm" onClick={onDismiss} type="button">
          Dismiss
        </button>
      )}
    </div>
  );
}

export function LoadingState({ label = "Loading..." }) {
  return (
    <div className="state-box">
      <Loader2
        size={22}
        style={{ animation: "spin 1s linear infinite", marginBottom: 8, color: "var(--accent)" }}
      />
      <div>{label}</div>
    </div>
  );
}

export function EmptyState({ title, description, action }) {
  return (
    <div className="state-box">
      <FileWarning size={26} style={{ marginBottom: 8, color: "var(--text-muted)" }} />
      <div style={{ fontWeight: 600, color: "var(--text-primary)", marginBottom: 4 }}>{title}</div>
      {description && <div style={{ fontSize: 13, marginBottom: 14 }}>{description}</div>}
      {action}
    </div>
  );
}

export function KpiCard({ label, value, meta, icon, accentColor }) {
  return (
    <div className="kpi-card">
      <div className="kpi-label">
        <span>{label}</span>
        {icon}
      </div>
      <div className="kpi-value" style={accentColor ? { color: accentColor } : undefined}>
        {value}
      </div>
      {meta && <div className="kpi-meta">{meta}</div>}
    </div>
  );
}
