#include "../include/journal_storage.hpp"

#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

JournalStorage::JournalStorage(std::string filename) : filename_(std::move(filename)) {
    fs::create_directories(fs::path(filename_).parent_path());
}

static std::uint64_t toMillis(std::chrono::system_clock::time_point tp) {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<milliseconds>(tp.time_since_epoch()).count());
}

static std::chrono::system_clock::time_point fromMillis(std::uint64_t ms) {
    using namespace std::chrono;
    return system_clock::time_point(milliseconds(ms));
}

void JournalStorage::writeString(std::ostream& out, const std::string& s) {
    std::uint32_t len = static_cast<std::uint32_t>(s.size());
    out.write(reinterpret_cast<const char*>(&len), 4);
    out.write(s.data(), len);
}

std::string JournalStorage::readString(std::istream& in) {
    std::uint32_t len = 0;
    in.read(reinterpret_cast<char*>(&len), 4);
    std::string s(len, '\0');
    if (len > 0) in.read(s.data(), len);
    return s;
}

void JournalStorage::writeValue(std::ostream& out, const Value& v) {
    std::uint8_t nullFlag = v.isNull() ? 1 : 0;
    out.write(reinterpret_cast<const char*>(&nullFlag), 1);
    if (v.isNull()) {
        std::uint8_t type = 0;
        out.write(reinterpret_cast<const char*>(&type), 1);
        return;
    }
    std::uint8_t type = (v.type() == DataType::Int) ? 0 : 1;
    out.write(reinterpret_cast<const char*>(&type), 1);
    if (v.type() == DataType::Int) {
        std::int32_t x = v.asInt();
        out.write(reinterpret_cast<const char*>(&x), 4);
    } else {
        writeString(out, v.asString());
    }
}

Value JournalStorage::readValue(std::istream& in) {
    std::uint8_t nullFlag = 0, type = 0;
    in.read(reinterpret_cast<char*>(&nullFlag), 1);
    in.read(reinterpret_cast<char*>(&type), 1);
    if (nullFlag) return Value::makeNull();
    if (type == 0) {
        std::int32_t x = 0;
        in.read(reinterpret_cast<char*>(&x), 4);
        return Value::makeInt(x);
    }
    return Value::makeString(readString(in));
}

void JournalStorage::writeRow(std::ostream& out, const Row& row) {
    std::uint32_t cnt = static_cast<std::uint32_t>(row.size());
    out.write(reinterpret_cast<const char*>(&cnt), 4);
    for (std::size_t i = 0; i < row.size(); ++i) {
        writeValue(out, row.at(i));
    }
}

Row JournalStorage::readRow(std::istream& in) {
    std::uint32_t cnt = 0;
    in.read(reinterpret_cast<char*>(&cnt), 4);
    std::vector<Value> vals;
    vals.reserve(cnt);
    for (std::uint32_t i = 0; i < cnt; ++i) {
        vals.push_back(readValue(in));
    }
    return Row(std::move(vals));
}

void JournalStorage::appendEntry(JournalOp op,
                                 const std::string& table,
                                 std::size_t rowIdx,
                                 const Row* rowA,
                                 const Row* rowB) {
    std::ofstream out(filename_, std::ios::binary | std::ios::app);
    if (!out) throw std::runtime_error("JournalStorage: cannot open " + filename_);

    std::uint64_t ts = toMillis(std::chrono::system_clock::now());
    out.write(reinterpret_cast<const char*>(&ts), 8);

    std::uint8_t opByte = static_cast<std::uint8_t>(op);
    out.write(reinterpret_cast<const char*>(&opByte), 1);

    writeString(out, table);

    std::uint64_t idx = static_cast<std::uint64_t>(rowIdx);
    if (op == JournalOp::Delete || op == JournalOp::Replace) {
        out.write(reinterpret_cast<const char*>(&idx), 8);
    }

    if (rowA) writeRow(out, *rowA);
    if (rowB) writeRow(out, *rowB);
}

void JournalStorage::logInsert(const std::string& table, const Row& row) {
    appendEntry(JournalOp::Insert, table, 0, &row, nullptr);
}

void JournalStorage::logDelete(const std::string& table, std::size_t rowIdx, const Row& deleted) {
    appendEntry(JournalOp::Delete, table, rowIdx, &deleted, nullptr);
}

void JournalStorage::logReplace(const std::string& table, std::size_t rowIdx,
                                const Row& oldRow, const Row& newRow) {
    appendEntry(JournalOp::Replace, table, rowIdx, &oldRow, &newRow);
}

std::vector<JournalEntry> JournalStorage::readAll() const {
    std::vector<JournalEntry> entries;
    if (!fs::exists(filename_)) return entries;

    std::ifstream in(filename_, std::ios::binary);
    if (!in) return entries;

    while (in.peek() != EOF) {
        JournalEntry e;
        std::uint64_t ts = 0;
        in.read(reinterpret_cast<char*>(&ts), 8);
        if (in.gcount() != 8) break;
        e.ts = fromMillis(ts);

        std::uint8_t opByte = 0;
        in.read(reinterpret_cast<char*>(&opByte), 1);
        e.op = static_cast<JournalOp>(opByte);

        e.table = readString(in);

        if (e.op == JournalOp::Delete || e.op == JournalOp::Replace) {
            std::uint64_t idx = 0;
            in.read(reinterpret_cast<char*>(&idx), 8);
            e.rowIdx = static_cast<std::size_t>(idx);
        }

        e.rowA = readRow(in);
        if (e.op == JournalOp::Replace) {
            e.rowB = readRow(in);
        }

        entries.push_back(std::move(e));
    }
    return entries;
}