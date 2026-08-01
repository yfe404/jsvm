#ifndef JSVM_BINDINGS_H_
#define JSVM_BINDINGS_H_

#include <string>

#include "include/v8.h"

namespace jsvm {

// Every C++ function pointer reachable from a snapshotted context must appear
// in this NULL-terminated array, in a stable order, and the identical array
// must be handed to both SnapshotCreator and
// Isolate::CreateParams::external_references. Reorder it and an old snapshot
// will call the wrong function. Add an entry without rebuilding the snapshot
// and V8 will abort on deserialization.
extern const intptr_t kExternalReferences[];

// V8 hashes the flag set into the snapshot and rejects a blob produced under a
// different one; Context::FromSnapshot then returns an empty MaybeLocal. The
// snapshot builder and the runner must apply IDENTICAL flags before
// V8::Initialize(), so this is the single source for both.
extern const char kV8Flags[];

// --- host functions exposed to JS ------------------------------------------
void Print(const v8::FunctionCallbackInfo<v8::Value>& args);

// Installs the global object shape. Called identically by mksnapshot_tool and
// by jsvm when running without a snapshot, so the two agree.
void InstallGlobals(v8::Isolate* isolate, v8::Local<v8::ObjectTemplate> global);

// --- small helpers ---------------------------------------------------------
v8::Local<v8::String> Str(v8::Isolate* isolate, const std::string& s);
std::string ToStdString(v8::Isolate* isolate, v8::Local<v8::Value> value);
void ReportException(v8::Isolate* isolate, v8::TryCatch* try_catch);

bool ReadFile(const std::string& path, std::string* out);
bool WriteFile(const std::string& path, const char* data, size_t len);
std::string ReadStdin();

}  // namespace jsvm

#endif  // JSVM_BINDINGS_H_
