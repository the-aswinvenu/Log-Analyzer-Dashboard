const path = require("path");

module.exports = {
  host: process.env.HOST || "127.0.0.1",
  port: Number(process.env.PORT) || 3000,
  cppServiceUrl: process.env.CPP_SERVICE_URL || "http://127.0.0.1:8080",
  uploadDir: path.resolve(__dirname, process.env.UPLOAD_DIR || "uploads"),
  maxFileSizeBytes: Number(process.env.MAX_FILE_SIZE_BYTES) || 50 * 1024 * 1024, // 50 MiB
  cppTimeoutMs: Number(process.env.CPP_TIMEOUT_MS) || 10000,
};
