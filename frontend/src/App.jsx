import React, { useCallback, useEffect, useState } from "react";
import { api } from "./api/client";
import { ErrorBanner } from "./components/Common";
import { Layout } from "./components/Layout";
import { ExplorerPage } from "./pages/ExplorerPage";
import { JobsPage } from "./pages/JobsPage";
import { OverviewPage } from "./pages/OverviewPage";

const DEFAULT_FILTERS = {
  q: "",
  severity: "",
  eventType: "",
  process: "",
  host: "",
  sourceIp: "",
  username: "",
  includeMalformed: "true",
  sortBy: "id",
  sortOrder: "asc",
  page: 1,
  limit: 50,
};

export default function App() {
  const [activeTab, setActiveTab] = useState("overview");
  const [selectedJobId, setSelectedJobId] = useState("");
  const [filters, setFilters] = useState(DEFAULT_FILTERS);

  const [health, setHealth] = useState(null);
  const [status, setStatus] = useState(null);
  const [jobs, setJobs] = useState([]);
  const [stats, setStats] = useState(null);
  const [loadingOverview, setLoadingOverview] = useState(true);
  const [globalError, setGlobalError] = useState("");
  const [refreshTick, setRefreshTick] = useState(0);

  const loadDashboardData = useCallback(async () => {
    setLoadingOverview(true);
    try {
      const [healthRes, statusRes, jobsRes, statsRes] = await Promise.all([
        api.getHealth().catch(() => null),
        api.getStatus().catch(() => null),
        api.listJobs({ limit: 50, offset: 0 }),
        api.getStatistics(selectedJobId ? { jobId: selectedJobId } : {}),
      ]);

      setHealth(healthRes?.data || null);
      setStatus(statusRes?.data || null);
      setJobs(jobsRes?.data || []);
      setStats(statsRes?.data || null);
      setGlobalError("");
    } catch (err) {
      setGlobalError(err.message || "Failed to reach backend API.");
    } finally {
      setLoadingOverview(false);
    }
  }, [selectedJobId]);

  useEffect(() => {
    loadDashboardData();
  }, [loadDashboardData, refreshTick]);

  // Poll every 1s whenever any job is PENDING or PROCESSING.
  const hasActiveJobs = jobs.some(
    (j) => j.status === "PENDING" || j.status === "PROCESSING"
  );
  useEffect(() => {
    if (!hasActiveJobs) return undefined;
    const timer = setInterval(() => {
      setRefreshTick((t) => t + 1);
    }, 1000);
    return () => clearInterval(timer);
  }, [hasActiveJobs]);

  const handleManualRefresh = () => {
    setRefreshTick((t) => t + 1);
  };

  const handleDrillDown = (patch) => {
    setFilters({ ...DEFAULT_FILTERS, ...patch, page: 1 });
    setActiveTab("explorer");
  };

  const handleJobSubmitted = () => {
    setRefreshTick((t) => t + 1);
  };

  return (
    <Layout
      activeTab={activeTab}
      onTabChange={setActiveTab}
      health={health}
      jobs={jobs}
      selectedJobId={selectedJobId}
      onSelectJobId={(id) => {
        setSelectedJobId(id);
        setFilters((prev) => ({ ...prev, page: 1 }));
      }}
      onRefresh={handleManualRefresh}
      refreshing={loadingOverview}
    >
      <ErrorBanner message={globalError} onDismiss={() => setGlobalError("")} />

      {activeTab === "overview" && (
        <OverviewPage
          stats={stats}
          status={status}
          loading={loadingOverview}
          error={globalError}
          onDrillDown={handleDrillDown}
          onGoToUpload={() => setActiveTab("jobs")}
        />
      )}

      {activeTab === "explorer" && (
        <ExplorerPage
          selectedJobId={selectedJobId}
          filters={filters}
          onFiltersChange={setFilters}
          refreshTick={refreshTick}
        />
      )}

      {activeTab === "jobs" && (
        <JobsPage
          jobs={jobs}
          loading={loadingOverview}
          maxFileSizeBytes={status?.maxFileSizeBytes}
          onJobSubmitted={handleJobSubmitted}
          onInspectLogs={(jobId) => {
            setSelectedJobId(jobId);
            setFilters({ ...DEFAULT_FILTERS, page: 1 });
            setActiveTab("explorer");
          }}
          onViewAnalytics={(jobId) => {
            setSelectedJobId(jobId);
            setActiveTab("overview");
          }}
        />
      )}
    </Layout>
  );
}
