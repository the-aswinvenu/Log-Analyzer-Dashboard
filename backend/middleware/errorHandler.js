class AppError extends Error {
  constructor(statusCode, code, message) {
    super(message);
    this.statusCode = statusCode;
    this.code = code;
  }
}

function errorHandler(err, req, res, _next) {
  if (res.headersSent) {
    return res.destroy();
  }

  // Handle Multer upload constraint failures cleanly as JSON rather than HTML.
  if (err && err.name === "MulterError") {
    const status = err.code === "LIMIT_FILE_SIZE" ? 413 : 400;
    const code = err.code === "LIMIT_FILE_SIZE" ? "PAYLOAD_TOO_LARGE" : "UPLOAD_ERROR";
    return res.status(status).json({
      success: false,
      error: { code, message: err.message },
    });
  }

  if (err instanceof AppError) {
    return res.status(err.statusCode).json({
      success: false,
      error: { code: err.code, message: err.message },
    });
  }

  console.error("[express] Unexpected error:", err);
  return res.status(500).json({
    success: false,
    error: { code: "INTERNAL_ERROR", message: "Internal backend error" },
  });
}

module.exports = { AppError, errorHandler };
