#include "core/export_formatter.hpp"

#include <cctype>
#include <cstdio>
#include <sstream>

namespace log_analyzer::core {

namespace {

[[nodiscard]] std::string lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

void append_csv_field(std::string& out, std::string_view field) {
    const bool needs_quotes = field.find_first_of(",\"\n\r") != std::string_view::npos;
    if (!needs_quotes) {
        out.append(field);
        return;
    }
    out.push_back('"');
    for (char ch : field) {
        if (ch == '"') {
            out.append("\"\"");
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
}

void append_json_escaped(std::string& out, std::string_view s) {
    out.push_back('"');
    for (unsigned char ch : s) {
        switch (ch) {
        case '"':
            out.append("\\\"");
            break;
        case '\\':
            out.append("\\\\");
            break;
        case '\b':
            out.append("\\b");
            break;
        case '\f':
            out.append("\\f");
            break;
        case '\n':
            out.append("\\n");
            break;
        case '\r':
            out.append("\\r");
            break;
        case '\t':
            out.append("\\t");
            break;
        default:
            if (ch < 0x20) {
                char hex[8]{};
                std::snprintf(hex, sizeof(hex), "\\u%04x", ch);
                out.append(hex);
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

void append_json_opt_str(std::string& out, const std::optional<std::string>& val) {
    if (val.has_value()) {
        append_json_escaped(out, *val);
    } else {
        out.append("null");
    }
}

} // namespace

std::optional<ExportFormat> parse_export_format(std::string_view raw) noexcept {
    const std::string low = lower_ascii(raw);
    if (low == "txt" || low == "text") {
        return ExportFormat::Txt;
    }
    if (low == "csv") {
        return ExportFormat::Csv;
    }
    if (low == "jsonl" || low == "ndjson") {
        return ExportFormat::Jsonl;
    }
    return std::nullopt;
}

std::string_view content_type_for(ExportFormat fmt) noexcept {
    switch (fmt) {
    case ExportFormat::Txt:
        return "text/plain; charset=utf-8";
    case ExportFormat::Csv:
        return "text/csv; charset=utf-8";
    case ExportFormat::Jsonl:
        return "application/x-ndjson; charset=utf-8";
    }
    return "text/plain; charset=utf-8";
}

std::string_view extension_for(ExportFormat fmt) noexcept {
    switch (fmt) {
    case ExportFormat::Txt:
        return "txt";
    case ExportFormat::Csv:
        return "csv";
    case ExportFormat::Jsonl:
        return "jsonl";
    }
    return "txt";
}

std::string format_export_header(ExportFormat fmt) {
    if (fmt == ExportFormat::Csv) {
        return "id,job_id,line_number,timestamp,timestamp_iso,hostname,process_name,pid,"
               "severity,event_type,username,source_ip,source_port,is_malformed,message,raw_line\n";
    }
    return {};
}

std::string format_export_record(ExportFormat fmt, const LogRecord& record) {
    if (fmt == ExportFormat::Txt) {
        std::string out;
        out.reserve(record.raw_line.size() + 1);
        out.append(record.raw_line);
        out.push_back('\n');
        return out;
    }

    if (fmt == ExportFormat::Csv) {
        std::string out;
        out.reserve(record.raw_line.size() * 2 + 64);
        out.append(std::to_string(record.id));
        out.push_back(',');
        append_csv_field(out, record.job_id);
        out.push_back(',');
        out.append(std::to_string(record.line_number));
        out.push_back(',');
        append_csv_field(out, record.timestamp ? record.timestamp->raw : "");
        out.push_back(',');
        append_csv_field(out,
                         (record.timestamp && record.timestamp->iso_utc)
                             ? *record.timestamp->iso_utc
                             : "");
        out.push_back(',');
        append_csv_field(out, record.hostname);
        out.push_back(',');
        append_csv_field(out, record.process_name);
        out.push_back(',');
        if (record.pid.has_value()) {
            out.append(std::to_string(*record.pid));
        }
        out.push_back(',');
        append_csv_field(out, to_string(record.severity));
        out.push_back(',');
        append_csv_field(out, to_string(record.event_type));
        out.push_back(',');
        append_csv_field(out, record.username.value_or(""));
        out.push_back(',');
        append_csv_field(out, record.source_ip.value_or(""));
        out.push_back(',');
        if (record.source_port.has_value()) {
            out.append(std::to_string(*record.source_port));
        }
        out.push_back(',');
        out.append(record.is_malformed ? "true" : "false");
        out.push_back(',');
        append_csv_field(out, record.message);
        out.push_back(',');
        append_csv_field(out, record.raw_line);
        out.push_back('\n');
        return out;
    }

    // ExportFormat::Jsonl
    std::string out;
    out.reserve(record.raw_line.size() * 2 + 128);
    out.append("{\"id\":");
    out.append(std::to_string(record.id));
    out.append(",\"jobId\":");
    append_json_escaped(out, record.job_id);
    out.append(",\"lineNumber\":");
    out.append(std::to_string(record.line_number));
    out.append(",\"timestamp\":");
    if (record.timestamp.has_value()) {
        append_json_escaped(out, record.timestamp->raw);
    } else {
        out.append("null");
    }
    out.append(",\"timestampIso\":");
    if (record.timestamp.has_value()) {
        append_json_opt_str(out, record.timestamp->iso_utc);
    } else {
        out.append("null");
    }
    out.append(",\"hostname\":");
    append_json_escaped(out, record.hostname);
    out.append(",\"processName\":");
    append_json_escaped(out, record.process_name);
    out.append(",\"pid\":");
    if (record.pid.has_value()) {
        out.append(std::to_string(*record.pid));
    } else {
        out.append("null");
    }
    out.append(",\"severity\":");
    append_json_escaped(out, to_string(record.severity));
    out.append(",\"eventType\":");
    append_json_escaped(out, to_string(record.event_type));
    out.append(",\"username\":");
    append_json_opt_str(out, record.username);
    out.append(",\"sourceIp\":");
    append_json_opt_str(out, record.source_ip);
    out.append(",\"sourcePort\":");
    if (record.source_port.has_value()) {
        out.append(std::to_string(*record.source_port));
    } else {
        out.append("null");
    }
    out.append(",\"isMalformed\":");
    out.append(record.is_malformed ? "true" : "false");
    out.append(",\"message\":");
    append_json_escaped(out, record.message);
    out.append(",\"rawLine\":");
    append_json_escaped(out, record.raw_line);
    out.append("}\n");
    return out;
}

} // namespace log_analyzer::core
