const fs = require("fs");
const path = require("path");
const express = require("express");
const config = require("./config");
const { errorHandler } = require("./middleware/errorHandler");
const uploadRoutes = require("./routes/upload");
const internalRoutes = require("./routes/internal");
const apiRoutes = require("./routes/api");

const app = express();
app.use(express.json({ limit: "1mb" }));

app.use("/", uploadRoutes);
app.use("/internal", internalRoutes);
app.use("/api", apiRoutes);

const frontendDistDir = path.resolve(__dirname, "..", "frontend", "dist");
if (fs.existsSync(frontendDistDir)) {
  app.use(express.static(frontendDistDir));
}

app.get("/", (_req, res) => {
  res.json({ success: true, data: { service: "log-analyzer-express", status: "ok" } });
});

app.use(errorHandler);

if (require.main === module) {
  app.listen(config.port, config.host, () => {
    console.log(`Express gateway listening on http://${config.host}:${config.port}`);
  });
}

module.exports = app;
