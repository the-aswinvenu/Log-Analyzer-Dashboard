import React from "react";
import { AlertOctagon, CheckCircle2, Database, KeyRound, ShieldAlert, Terminal } from "lucide-react";
import {
  ActivityTimelineChart,
  HorizontalBarList,
  SeverityDistributionChart,
} from "../components/Charts";
import { EmptyState, KpiCard, LoadingState } from "../components/Common";
import { formatDuration, formatNumber } from "../utils/formatters";

export function OverviewPage({
  stats,
  status,
  loading,
  error,
  onDrillDown,
  onGoToUpload,
}) {
  if (loading && !stats) {
    return <LoadingState label="Computing log analytics..." />;
  }

  if (error && !stats) {
    return (
      <div className="panel">
        <EmptyState
          title="Backend service unavailable"
          description="Ensure both the Express server (port 3000) and C++ analysis service (port 8080) are running."
        />
      </div>
    );
  }

  if (!stats || stats.totalRecords === 0) {
    return (
      <div className="panel">
        <EmptyState
          title="No log records ingested yet"
          description="Upload a Linux syslog or auth log file to populate security analytics and visualizations."
          action={
            <button type="button" className="btn btn-primary" onClick={onGoToUpload}>
              Upload Log File
            </button>
          }
        />
      </div>
    );
  }

  const sevMap = new Map((stats.severityDistribution || []).map((b) => [b.key, b.count]));
  const criticalAndError = (sevMap.get("CRITICAL") || 0) + (sevMap.get("ERROR") || 0);
  const auth = stats.authSummary || {};
  const sshTotalFail =
    (auth.sshFailureCount || 0) +
    (auth.sshInvalidUserCount || 0) +
    (auth.sshRepeatedFailureCount || 0);

  return (
    <div>
      <div className="kpi-grid">
        <KpiCard
          label="Total Log Records"
          value={formatNumber(stats.totalRecords)}
          meta={`${formatNumber(stats.parsedRecords)} parsed • ${formatNumber(stats.malformedRecords)} malformed`}
          icon={<Database size={15} color="var(--accent)" />}
        />
        <KpiCard
          label="Critical & Error"
          value={formatNumber(criticalAndError)}
          meta={`${formatNumber(sevMap.get("CRITICAL") || 0)} critical • ${formatNumber(sevMap.get("ERROR") || 0)} error`}
          accentColor={criticalAndError > 0 ? "var(--sev-critical)" : undefined}
          icon={<AlertOctagon size={15} color="var(--sev-critical)" />}
        />
        <KpiCard
          label="SSH Auth Failures"
          value={formatNumber(sshTotalFail)}
          meta={`${formatNumber(auth.sshRepeatedFailureCount || 0)} brute-force bursts • ${formatNumber(auth.sshSuccessCount || 0)} logins`}
          accentColor={sshTotalFail > 0 ? "var(--sev-warn)" : undefined}
          icon={<KeyRound size={15} color="var(--sev-warn)" />}
        />
        <KpiCard
          label="Sudo Activity"
          value={formatNumber((auth.sudoCommandCount || 0) + (auth.sudoFailureCount || 0))}
          meta={`${formatNumber(auth.sudoCommandCount || 0)} commands • ${formatNumber(auth.sudoFailureCount || 0)} denied`}
          icon={<Terminal size={15} color="var(--accent)" />}
        />
        <KpiCard
          label="Processing Jobs"
          value={`${formatNumber(stats.completedJobs)} / ${formatNumber(stats.totalJobs)}`}
          meta={
            status
              ? `Uptime ${formatDuration(status.uptimeSeconds)} • ${status.activeJobs} active`
              : `${formatNumber(stats.failedJobs)} failed`
          }
          icon={<CheckCircle2 size={15} color="var(--sev-info)" />}
        />
      </div>

      <div className="grid-2">
        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Activity Timeline</h2>
              <div className="panel-subtitle">Hourly record volume grouped by severity</div>
            </div>
          </div>
          <ActivityTimelineChart timeline={stats.timeline} />
        </section>

        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Severity Distribution</h2>
              <div className="panel-subtitle">Click a severity level to inspect matching logs</div>
            </div>
          </div>
          <SeverityDistributionChart
            buckets={stats.severityDistribution}
            total={stats.totalRecords}
            onSelectSeverity={(sev) => onDrillDown({ severity: sev })}
          />
        </section>
      </div>

      <div className="grid-3">
        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Security Events</h2>
              <div className="panel-subtitle">Deterministic rule classification</div>
            </div>
            <ShieldAlert size={16} color="var(--text-muted)" />
          </div>
          <HorizontalBarList
            items={(stats.eventDistribution || []).slice(0, 8)}
            barColor="#0ea5e9"
            onItemClick={(eventType) => onDrillDown({ eventType })}
          />
        </section>

        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Top Processes</h2>
              <div className="panel-subtitle">Click a process to filter explorer</div>
            </div>
          </div>
          <HorizontalBarList
            items={stats.topProcesses}
            barColor="#10b981"
            onItemClick={(process) => onDrillDown({ process })}
          />
        </section>

        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Top Offending Source IPs</h2>
              <div className="panel-subtitle">SSH failures & invalid user probes</div>
            </div>
          </div>
          <HorizontalBarList
            items={auth.topOffendingIps}
            emptyText="No offending source IPs detected."
            barColor="#f43f5e"
            onItemClick={(sourceIp) => onDrillDown({ sourceIp })}
          />
        </section>
      </div>

      <div className="grid-2">
        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Top Targeted Usernames</h2>
              <div className="panel-subtitle">Accounts targeted in SSH & sudo failures</div>
            </div>
          </div>
          <HorizontalBarList
            items={auth.topTargetedUsers}
            emptyText="No failed auth usernames recorded."
            barColor="#f59e0b"
            onItemClick={(username) => onDrillDown({ username })}
          />
        </section>

        <section className="panel">
          <div className="panel-header">
            <div>
              <h2 className="panel-title">Top Hosts</h2>
              <div className="panel-subtitle">Click a host to filter explorer</div>
            </div>
          </div>
          <HorizontalBarList
            items={stats.topHosts}
            emptyText="No hostnames extracted."
            barColor="#818cf8"
            onItemClick={(host) => onDrillDown({ host })}
          />
        </section>
      </div>
    </div>
  );
}
