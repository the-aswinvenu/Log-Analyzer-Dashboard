const MAX_TRACKED_CALLBACKS = 1000;
const callbacks = new Map();

function recordCallback(payload) {
  if (callbacks.size >= MAX_TRACKED_CALLBACKS) {
    const oldestKey = callbacks.keys().next().value;
    if (oldestKey !== undefined) {
      callbacks.delete(oldestKey);
    }
  }
  callbacks.set(payload.jobId, {
    ...payload,
    receivedAt: new Date().toISOString(),
  });
}

function getCallback(jobId) {
  return callbacks.get(jobId) || null;
}

module.exports = { recordCallback, getCallback };
