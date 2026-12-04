import React, { useMemo, useState } from "react";
import { SEVERITIES, SEVERITY_META, formatNumber } from "../utils/formatters";

export function SeverityDistributionChart({ buckets = [], total = 0, onSelectSeverity }) {
  const ordered = useMemo(() => {
    const map = new Map(buckets.map((b) => [b.key, b.count]));
    return SEVERITIES.filter((s) => (map.get(s) || 0) > 0).map((s) => ({
      key: s,
      count: map.get(s) || 0,
    }));
  }, [buckets]);

  if (ordered.length === 0 || total === 0) {
    return <div className="state-box">No severity data available yet.</div>;
  }

  const radius = 52;
  const circumference = 2 * Math.PI * radius;
  let offset = 0;

  return (
    <div style={{ display: "flex", alignItems: "center", gap: 24, flexWrap: "wrap" }}>
      <svg width="144" height="144" viewBox="0 0 144 144" aria-label="Severity distribution donut">
        <circle
          cx="72"
          cy="72"
          r={radius}
          fill="none"
          stroke="var(--bg-canvas)"
          strokeWidth="18"
        />
        {ordered.map((item) => {
          const frac = item.count / total;
          const segLen = frac * circumference;
          const dashArray = `${segLen} ${circumference - segLen}`;
          const currentOffset = offset;
          offset += segLen;
          const color = (SEVERITY_META[item.key] || SEVERITY_META.UNKNOWN).color;
          return (
            <circle
              key={item.key}
              cx="72"
              cy="72"
              r={radius}
              fill="none"
              stroke={color}
              strokeWidth="18"
              strokeDasharray={dashArray}
              strokeDashoffset={-currentOffset}
              transform="rotate(-90 72 72)"
              style={{ cursor: onSelectSeverity ? "pointer" : "default" }}
              onClick={() => onSelectSeverity?.(item.key)}
            >
              <title>{`${item.key}: ${formatNumber(item.count)}`}</title>
            </circle>
          );
        })}
        <text
          x="72"
          y="69"
          textAnchor="middle"
          fill="var(--text-primary)"
          fontSize="18"
          fontWeight="700"
        >
          {formatNumber(total)}
        </text>
        <text x="72" y="86" textAnchor="middle" fill="var(--text-muted)" fontSize="11">
          records
        </text>
      </svg>

      <div style={{ flex: 1, minWidth: 180, display: "flex", flexDirection: "column", gap: 6 }}>
        {ordered.map((item) => {
          const pct = ((item.count / total) * 100).toFixed(1);
          const color = (SEVERITY_META[item.key] || SEVERITY_META.UNKNOWN).color;
          return (
            <div
              key={item.key}
              className={`bar-row ${onSelectSeverity ? "clickable" : ""}`}
              onClick={() => onSelectSeverity?.(item.key)}
              title={onSelectSeverity ? `Filter logs by ${item.key}` : undefined}
            >
              <div className="bar-row-head">
                <span style={{ display: "inline-flex", alignItems: "center", gap: 7 }}>
                  <span
                    style={{
                      width: 8,
                      height: 8,
                      borderRadius: "50%",
                      background: color,
                    }}
                  />
                  <span>{item.key}</span>
                </span>
                <span className="mono" style={{ color: "var(--text-secondary)" }}>
                  {formatNumber(item.count)} ({pct}%)
                </span>
              </div>
              <div className="bar-track">
                <div className="bar-fill" style={{ width: `${pct}%`, background: color }} />
              </div>
            </div>
          );
        })}
      </div>
    </div>
  );
}

export function ActivityTimelineChart({ timeline = [] }) {
  const [hovered, setHovered] = useState(null);

  const grouped = useMemo(() => {
    const byHour = new Map();
    for (const item of timeline) {
      if (!byHour.has(item.hourBucket)) {
        byHour.set(item.hourBucket, { hour: item.hourBucket, total: 0, bySeverity: {} });
      }
      const entry = byHour.get(item.hourBucket);
      entry.total += item.count;
      entry.bySeverity[item.severity] = (entry.bySeverity[item.severity] || 0) + item.count;
    }
    return Array.from(byHour.values()).sort((a, b) => a.hour.localeCompare(b.hour));
  }, [timeline]);

  if (grouped.length === 0) {
    return <div className="state-box">No timestamped records available for timeline.</div>;
  }

  const maxTotal = Math.max(...grouped.map((g) => g.total), 1);
  const chartHeight = 160;
  const barWidth = Math.max(18, Math.min(44, Math.floor(560 / grouped.length) - 8));
  const chartWidth = Math.max(580, grouped.length * (barWidth + 10) + 40);

  return (
    <div>
      <div style={{ overflowX: "auto" }}>
        <svg
          width="100%"
          height={chartHeight + 44}
          viewBox={`0 0 ${chartWidth} ${chartHeight + 44}`}
          aria-label="Hourly activity timeline"
        >
          {[0.25, 0.5, 0.75, 1].map((tick) => {
            const y = chartHeight - tick * (chartHeight - 16);
            return (
              <line
                key={tick}
                x1="0"
                y1={y}
                x2={chartWidth}
                y2={y}
                stroke="var(--border-subtle)"
                strokeDasharray="3 3"
              />
            );
          })}

          {grouped.map((bucket, idx) => {
            const x = 16 + idx * (barWidth + 10);
            let yCursor = chartHeight;
            const segments = [];
            for (const sev of [...SEVERITIES].reverse()) {
              const count = bucket.bySeverity[sev] || 0;
              if (count === 0) continue;
              const h = Math.max(2, (count / maxTotal) * (chartHeight - 18));
              yCursor -= h;
              segments.push({
                sev,
                count,
                y: yCursor,
                h,
                color: (SEVERITY_META[sev] || SEVERITY_META.UNKNOWN).color,
              });
            }

            const showLabel = grouped.length <= 12 || idx % Math.ceil(grouped.length / 8) === 0;
            const shortLabel = bucket.hour.replace(/^--/, "");

            return (
              <g
                key={bucket.hour}
                onMouseEnter={() => setHovered(bucket)}
                onMouseLeave={() => setHovered(null)}
                style={{ cursor: "pointer" }}
              >
                <rect
                  x={x - 2}
                  y={0}
                  width={barWidth + 4}
                  height={chartHeight}
                  fill={hovered?.hour === bucket.hour ? "rgba(56, 189, 248, 0.08)" : "transparent"}
                  rx="4"
                />
                {segments.map((seg) => (
                  <rect
                    key={seg.sev}
                    x={x}
                    y={seg.y}
                    width={barWidth}
                    height={seg.h}
                    fill={seg.color}
                    rx="2"
                  />
                ))}
                {showLabel && (
                  <text
                    x={x + barWidth / 2}
                    y={chartHeight + 18}
                    textAnchor="middle"
                    fill="var(--text-muted)"
                    fontSize="10"
                  >
                    {shortLabel}
                  </text>
                )}
              </g>
            );
          })}
        </svg>
      </div>

      <div
        style={{
          minHeight: 22,
          marginTop: 6,
          fontSize: 12,
          color: "var(--text-secondary)",
          display: "flex",
          gap: 12,
          flexWrap: "wrap",
        }}
      >
        {hovered ? (
          <>
            <span className="mono" style={{ color: "var(--text-primary)" }}>
              {hovered.hour}
            </span>
            <span>Total: {formatNumber(hovered.total)}</span>
            {Object.entries(hovered.bySeverity).map(([sev, cnt]) => (
              <span key={sev} style={{ color: (SEVERITY_META[sev] || SEVERITY_META.UNKNOWN).color }}>
                {sev}: {formatNumber(cnt)}
              </span>
            ))}
          </>
        ) : (
          <span style={{ color: "var(--text-muted)" }}>
            Hover a bar to inspect hourly severity counts.
          </span>
        )}
      </div>
    </div>
  );
}

export function HorizontalBarList({
  items = [],
  emptyText = "No data recorded.",
  barColor = "#38bdf8",
  onItemClick,
}) {
  if (!items || items.length === 0) {
    return <div className="state-box" style={{ padding: "22px 12px" }}>{emptyText}</div>;
  }
  const maxVal = Math.max(...items.map((i) => i.count), 1);

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 6 }}>
      {items.map((item) => {
        const pct = ((item.count / maxVal) * 100).toFixed(1);
        return (
          <div
            key={item.key}
            className={`bar-row ${onItemClick ? "clickable" : ""}`}
            onClick={() => onItemClick?.(item.key)}
          >
            <div className="bar-row-head">
              <span className="mono" style={{ overflow: "hidden", textOverflow: "ellipsis" }}>
                {item.key}
              </span>
              <span className="mono" style={{ color: "var(--text-secondary)" }}>
                {formatNumber(item.count)}
              </span>
            </div>
            <div className="bar-track">
              <div className="bar-fill" style={{ width: `${pct}%`, background: barColor }} />
            </div>
          </div>
        );
      })}
    </div>
  );
}
