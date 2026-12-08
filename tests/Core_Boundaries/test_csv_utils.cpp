// Deferred regression cases: no compiler was run during the source pass.
#include "../../src/Utilities/Loom_CsvUtils.h"
#include <assert.h>
#include <string>

struct Output {
    std::string bytes;
    size_t failAfter = SIZE_MAX;
    size_t write(uint8_t value) {
        if (bytes.size() >= failAfter) {
            return 0;
        }
        bytes += static_cast<char>(value);
        return 1;
    }
};

struct Input {
    const char *remaining;
    int read() {
        return *remaining ? static_cast<unsigned char>(*remaining++) : -1;
    }
};

int main() {
    Output plain;
    assert(loomCsv::writeText(plain, "temperature"));
    assert(plain.bytes == "temperature"); // Ordinary existing cells keep their exact bytes.
    Output quoted;
    assert(loomCsv::writeText(quoted, "a,\"b\"\r\nc"));
    assert(quoted.bytes == "\"a,\"\"b\"\"\r\nc\"");
    Output empty;
    assert(loomCsv::writeText(empty, nullptr, 0));
    assert(!loomCsv::writeText(empty, nullptr, 1));
    const char withNull[] = {'a', '\0', 'b'};
    assert(!loomCsv::writeText(empty, withNull, sizeof(withNull)));
    assert(empty.bytes.empty()); // Reject before any field bytes, never silently shorten it.
    for (size_t failure = 0; failure < quoted.bytes.size(); ++failure) {
        Output shortWrite;
        shortWrite.failAfter = failure;
        assert(!loomCsv::writeText(shortWrite, "a,\"b\"\r\nc"));
        assert(shortWrite.bytes.size() == failure);
    }
    Output nested;
    loomCsv::QuotedJsonWriter<Output> writer(nested);
    const uint8_t json[] = "{\"a\":[1,2]}";
    assert(writer.write(json, sizeof(json) - 1) == sizeof(json) - 1);
    assert(nested.bytes == "{\"\"a\"\":[1,2]}");
    for (size_t failure = 0; failure < nested.bytes.size(); ++failure) {
        Output shortWrite;
        shortWrite.failAfter = failure;
        loomCsv::QuotedJsonWriter<Output> failingWriter(shortWrite);
        assert(failingWriter.write(json, sizeof(json) - 1) < sizeof(json) - 1);
    }
    for (const char *header : {"\r\nID,", "GNSS,0.000000,-123.279638\r\nID,",
                               "GNSS,-90.000000,-180.000000\r\nID,"}) {
        Input input{header};
        assert(loomCsv::skipLocationHeader(input));
        assert(input.read() == 'I');
    }
    for (const char *header : {"ID,,\r\n", "GNSS,1.000000\r\nID,", "GNSS,,1.000000\r\nID,",
                               "GNSS,0.0,1.0\r", "GNSS,0.0,1.0\nID,",
                               "GNSS,0.00000000000000000000000000,1.0\r\nID,"}) {
        Input input{header};
        assert(!loomCsv::skipLocationHeader(input));
    }
    return 0;
}
