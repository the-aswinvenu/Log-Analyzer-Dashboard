import React from "react";
import { Activity, BarChart3, FileText, RefreshCw, ShieldAlert, UploadCloud } from "lucide-react";

const TABS = [
  { id: "overview", label: "Overview", icon: BarChart3 },
  { id: "explorer", label: "Log Explorer", icon: FileText },
  { id: "jobs", label: "Uploads & Jobs", icon: UploadCloud },
];

export function Layout({
  activeTab,
  onTabChange,
  health,
  jobs,
  selectedJobId,
  onSelectJobId,
  onRefresh,
  refreshing,
  children,
}) {
  const cppBackend = health?.cppService?.backend;
  const isHealthy = health?.express === "ok" && Boolean(health?.cppService);

  return (
    <div className="app-shell">
      <header className="topbar">
        <div className="topbar-inner">
          <div className="brand">
            <div className="brand-icon">
              <ShieldAlert size={20} />
            </div>
            <div>
              <div className="brand-title">Log Analyzer Dashboard</div>
              <div className="brand-sub">
                Express Gateway &bull; C++17 Engine{cppBackend ? ` (${cppBackend})` : ""}
              </div>
            </div>
          </div>

          <nav className="nav-tabs" aria-label="Primary navigation">
            {TABS.map((tab) => {
              const Icon = tab.icon;
              return (
                <button
                  key={tab.id}
                  type="button"
                  className={`nav-tab ${activeTab === tab.id ? "active" : ""}`}
                  onClick={() => onTabChange(tab.id)}
                >
                  <Icon size={15} />
                  <span>{tab.label}</span>
                </button>
              );
            })}
          </nav>

          <div className="topbar-controls">
            <select
              aria-label="Filter scope by job"
              className="control-select"
              value={selectedJobId}
              onChange={(e) => onSelectJobId(e.target.value)}
            >
              <option value="">All Jobs ({jobs.length})</option>
              {jobs.map((job) => (
                <option key={job.jobId} value={job.jobId}>
                  {job.originalFilename} ({job.status})
                </option>
              ))}
            </select>

            <button
              type="button"
              className="btn"
              onClick={onRefresh}
              disabled={refreshing}
              title="Refresh data"
            >
              <RefreshCw size={14} />
              <span>Refresh</span>
            </button>

            <div className="health-pill" title="Backend connectivity">
              <span className={`health-dot ${isHealthy ? "ok" : "down"}`} />
              <Activity size={13} />
              <span>{isHealthy ? "Online" : "Offline"}</span>
            </div>
          </div>
        </div>
      </header>

      <main className="main-container">{children}</main>
    </div>
  );
}
