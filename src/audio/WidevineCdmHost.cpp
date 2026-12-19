#include "WidevineCdmHost.h"

#include <dlfcn.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

#include "content_decryption_module.h"

namespace fs = std::filesystem;

namespace orchard {

namespace {

class CdmBufferImpl final : public cdm::Buffer {
 public:
  explicit CdmBufferImpl(uint32_t capacity) : storage_(capacity) {}

  void Destroy() override { delete this; }
  uint32_t Capacity() const override { return static_cast<uint32_t>(storage_.capacity()); }
  uint8_t* Data() override { return storage_.data(); }
  void SetSize(uint32_t size) override {
    if (size <= storage_.capacity()) {
      size_ = size;
    }
  }
  uint32_t Size() const override { return size_; }

 private:
  ~CdmBufferImpl() override = default;
  std::vector<uint8_t> storage_;
  uint32_t size_ = 0;
};

class DecryptedBlockImpl final : public cdm::DecryptedBlock {
 public:
  ~DecryptedBlockImpl() override {
    if (buffer_) {
      buffer_->Destroy();
      buffer_ = nullptr;
    }
  }

  void SetDecryptedBuffer(cdm::Buffer* buffer) override { buffer_ = buffer; }
  cdm::Buffer* DecryptedBuffer() override { return buffer_; }
  void SetTimestamp(int64_t timestamp) override { timestamp_ = timestamp; }
  int64_t Timestamp() const override { return timestamp_; }

 private:
  cdm::Buffer* buffer_ = nullptr;
  int64_t timestamp_ = 0;
};

class LocalFileIO final : public cdm::FileIO {
 public:
  LocalFileIO(std::string baseDir, cdm::FileIOClient* client)
      : baseDir_(std::move(baseDir)), client_(client) {}

  void Open(const char* fileName, uint32_t fileNameSize) override {
    if (!client_) return;
    std::string name(fileName, fileNameSize);
    if (name.empty() || name[0] == '_' || name.find("..") != std::string::npos ||
        name.find('/') != std::string::npos) {
      client_->OnOpenComplete(cdm::FileIOClient::Status::kError);
      return;
    }
    std::error_code ec;
    fs::create_directories(baseDir_, ec);
    filePath_ = (fs::path(baseDir_) / name).string();
    opened_ = true;
    client_->OnOpenComplete(cdm::FileIOClient::Status::kSuccess);
  }

  void Read() override {
    if (!client_ || !opened_) {
      if (client_) client_->OnReadComplete(cdm::FileIOClient::Status::kError, nullptr, 0);
      return;
    }
    std::ifstream in(filePath_, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
      client_->OnReadComplete(cdm::FileIOClient::Status::kSuccess, nullptr, 0);
      return;
    }
    const auto len = in.tellg();
    if (len <= 0) {
      client_->OnReadComplete(cdm::FileIOClient::Status::kSuccess, nullptr, 0);
      return;
    }
    std::vector<uint8_t> data(static_cast<size_t>(len));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(data.data()), len);
    client_->OnReadComplete(cdm::FileIOClient::Status::kSuccess, data.data(),
                            static_cast<uint32_t>(data.size()));
  }

  void Write(const uint8_t* data, uint32_t dataSize) override {
    if (!client_ || !opened_) {
      if (client_) client_->OnWriteComplete(cdm::FileIOClient::Status::kError);
      return;
    }
    if (!data || dataSize == 0) {
      std::error_code ec;
      fs::remove(filePath_, ec);
      client_->OnWriteComplete(cdm::FileIOClient::Status::kSuccess);
      return;
    }
    std::ofstream out(filePath_, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
      client_->OnWriteComplete(cdm::FileIOClient::Status::kError);
      return;
    }
    out.write(reinterpret_cast<const char*>(data), dataSize);
    out.flush();
    client_->OnWriteComplete(out.good() ? cdm::FileIOClient::Status::kSuccess
                                        : cdm::FileIOClient::Status::kError);
  }

  void Close() override { delete this; }

 private:
  ~LocalFileIO() override = default;
  std::string baseDir_;
  std::string filePath_;
  cdm::FileIOClient* client_ = nullptr;
  bool opened_ = false;
};

using InitCdmModuleFunc = void (*)();
using DeinitCdmModuleFunc = void (*)();
using CreateCdmInstanceFunc = void* (*)(int, const char*, uint32_t, ::GetCdmHostFunc, void*);
using GetCdmVersionFunc = const char* (*)();

}  // namespace

struct WidevineCdmHost::Impl final : public cdm::Host_11 {
  void* dlHandle = nullptr;
  DeinitCdmModuleFunc deinitFn = nullptr;
  cdm::ContentDecryptionModule_10* cdm = nullptr;
  std::string storageDir;
  std::string version;
  std::mutex mutex;

  bool initialized = false;
  uint32_t nextPromiseId = 1;

  // Synchronous promise state captured during CDM callbacks.
  uint32_t activePromiseId = 0;
  bool promiseResolved = false;
  bool promiseRejected = false;
  std::string lastError;
  std::string resolvedSessionId;
  std::vector<uint8_t> lastChallenge;
  bool hasUsableKey = false;

  static void* getCdmHostCallback(int hostInterfaceVersion, void* userData) {
    auto* self = static_cast<Impl*>(userData);
    if (hostInterfaceVersion == cdm::Host_11::kVersion) {
      return static_cast<cdm::Host_11*>(self);
    }
    if (hostInterfaceVersion == cdm::Host_10::kVersion) {
      return reinterpret_cast<cdm::Host_10*>(static_cast<cdm::Host_11*>(self));
    }
    return nullptr;
  }

  cdm::Buffer* Allocate(uint32_t capacity) override {
    if (capacity == 0) capacity = 1;
    return new CdmBufferImpl(capacity);
  }

  void SetTimer(int64_t /*delay_ms*/, void* /*context*/) override {}

  cdm::Time GetCurrentWallTime() override {
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
  }

  void OnInitialized(bool success) override { initialized = success; }

  void OnResolveKeyStatusPromise(uint32_t promiseId, cdm::KeyStatus /*keyStatus*/) override {
    if (promiseId == activePromiseId) {
      promiseResolved = true;
    }
  }

  void OnResolveNewSessionPromise(uint32_t promiseId,
                                  const char* sessionId,
                                  uint32_t sessionIdSize) override {
    if (promiseId == activePromiseId) {
      promiseResolved = true;
      if (sessionId && sessionIdSize > 0) {
        resolvedSessionId.assign(sessionId, sessionIdSize);
      }
    }
  }

  void OnResolvePromise(uint32_t promiseId) override {
    if (promiseId == activePromiseId) {
      promiseResolved = true;
    }
  }

  void OnRejectPromise(uint32_t promiseId,
                       cdm::Exception exception,
                       uint32_t systemCode,
                       const char* errorMessage,
                       uint32_t errorMessageSize) override {
    if (promiseId == activePromiseId) {
      promiseRejected = true;
      lastError = "CDM rejected promise (exception=" + std::to_string(exception) +
                  ", systemCode=" + std::to_string(systemCode) + ")";
      if (errorMessage && errorMessageSize > 0) {
        lastError += ": " + std::string(errorMessage, errorMessageSize);
      }
    }
  }

  void OnSessionMessage(const char* sessionId,
                        uint32_t sessionIdSize,
                        cdm::MessageType /*messageType*/,
                        const char* message,
                        uint32_t messageSize) override {
    if (sessionId && sessionIdSize > 0 && resolvedSessionId.empty()) {
      resolvedSessionId.assign(sessionId, sessionIdSize);
    }
    if (message && messageSize > 0) {
      const auto* bytes = reinterpret_cast<const uint8_t*>(message);
      lastChallenge.assign(bytes, bytes + messageSize);
    }
  }

  void OnSessionKeysChange(const char* /*sessionId*/,
                           uint32_t /*sessionIdSize*/,
                           bool hasAdditionalUsableKey,
                           const cdm::KeyInformation* keysInfo,
                           uint32_t keysInfoCount) override {
    if (hasAdditionalUsableKey) {
      hasUsableKey = true;
    }
    for (uint32_t i = 0; i < keysInfoCount; ++i) {
      if (keysInfo[i].status == cdm::kUsable) {
        hasUsableKey = true;
      }
    }
  }

  void OnExpirationChange(const char* /*sessionId*/,
                          uint32_t /*sessionIdSize*/,
                          cdm::Time /*newExpiryTime*/) override {}

  void OnSessionClosed(const char* /*sessionId*/, uint32_t /*sessionIdSize*/) override {}

  void SendPlatformChallenge(const char* /*serviceId*/,
                             uint32_t /*serviceIdSize*/,
                             const char* /*challenge*/,
                             uint32_t /*challengeSize*/) override {}

  void EnableOutputProtection(uint32_t /*desiredProtectionMask*/) override {}

  void QueryOutputProtectionStatus() override {
    if (cdm) {
      cdm->OnQueryOutputProtectionStatus(cdm::kQuerySucceeded, cdm::kLinkTypeInternal,
                                          cdm::kProtectionNone);
    }
  }

  void OnDeferredInitializationDone(cdm::StreamType /*streamType*/,
                                    cdm::Status /*decoderStatus*/) override {}

  cdm::FileIO* CreateFileIO(cdm::FileIOClient* client) override {
    return new LocalFileIO(storageDir, client);
  }

  void RequestStorageId(uint32_t versionRequested) override {
    if (cdm) {
      static constexpr uint8_t kStorageId[] = "orchard-linux-cdm-storage-v1";
      cdm->OnStorageId(versionRequested == 0 ? 1 : versionRequested, kStorageId,
                       sizeof(kStorageId) - 1);
    }
  }

  void ReportMetrics(cdm::MetricName /*metricName*/, uint64_t /*value*/) override {}

  void resetPromise() {
    activePromiseId = nextPromiseId++;
    promiseResolved = false;
    promiseRejected = false;
    lastError.clear();
  }
};

WidevineCdmHost::WidevineCdmHost() : impl_(std::make_unique<Impl>()) {}

WidevineCdmHost::~WidevineCdmHost() { shutdown(); }

std::string WidevineCdmHost::findSystemWidevineLibrary() {
  const char* homeEnv = std::getenv("HOME");
  const std::string home = homeEnv ? homeEnv : "";

  std::vector<fs::path> searchRoots;
  if (!home.empty()) {
    searchRoots.emplace_back(home + "/.local/share/Orchard/WidevineCdm");
    searchRoots.emplace_back(home + "/.config/Sidra/WidevineCdm");
    searchRoots.emplace_back(home + "/.config/google-chrome/WidevineCdm");
    searchRoots.emplace_back(home + "/.config/BraveSoftware/Brave-Browser/WidevineCdm");
    searchRoots.emplace_back(home + "/.config/BraveSoftware/Brave-Origin/WidevineCdm");
    searchRoots.emplace_back(home + "/.config/chromium/WidevineCdm");
  }
  searchRoots.emplace_back("/opt/google/chrome/WidevineCdm");
  searchRoots.emplace_back("/usr/lib/chromium/WidevineCdm");
  searchRoots.emplace_back("/opt/brave-bin/WidevineCdm");

  for (const auto& root : searchRoots) {
    std::error_code ec;
    if (!fs::exists(root, ec)) continue;
    for (const auto& entry : fs::recursive_directory_iterator(root, ec)) {
      if (entry.is_regular_file(ec) && entry.path().filename() == "libwidevinecdm.so") {
        return entry.path().string();
      }
    }
  }
  return {};
}

bool WidevineCdmHost::initialize(const std::string& cdmLibraryPath,
                                 const std::string& storageDir,
                                 std::string* errorOut) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->cdm) return true;

  impl_->storageDir = storageDir;
  impl_->dlHandle = dlopen(cdmLibraryPath.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!impl_->dlHandle) {
    if (errorOut) *errorOut = std::string("dlopen failed: ") + dlerror();
    return false;
  }

  auto initFn = reinterpret_cast<InitCdmModuleFunc>(dlsym(impl_->dlHandle, "InitializeCdmModule_4"));
  impl_->deinitFn =
      reinterpret_cast<DeinitCdmModuleFunc>(dlsym(impl_->dlHandle, "DeinitializeCdmModule"));
  auto createFn =
      reinterpret_cast<CreateCdmInstanceFunc>(dlsym(impl_->dlHandle, "CreateCdmInstance"));
  auto versionFn = reinterpret_cast<GetCdmVersionFunc>(dlsym(impl_->dlHandle, "GetCdmVersion"));

  if (!initFn || !createFn) {
    if (errorOut) *errorOut = "Missing required CDM symbols in libwidevinecdm.so";
    dlclose(impl_->dlHandle);
    impl_->dlHandle = nullptr;
    return false;
  }

  initFn();
  if (versionFn) {
    const char* v = versionFn();
    if (v) impl_->version = v;
  }

  static constexpr char kKeySystem[] = "com.widevine.alpha";
  void* instance = createFn(cdm::ContentDecryptionModule_10::kVersion, kKeySystem,
                            sizeof(kKeySystem) - 1, &Impl::getCdmHostCallback, impl_.get());
  if (!instance) {
    if (errorOut) *errorOut = "CreateCdmInstance(10, com.widevine.alpha) returned null";
    return false;
  }

  impl_->cdm = static_cast<cdm::ContentDecryptionModule_10*>(instance);
  // Apple Music requires persistentState=true, distinctiveIdentifier=optional(false)
  impl_->cdm->Initialize(false, true, false);
  if (!impl_->initialized) {
    if (errorOut) *errorOut = "CDM OnInitialized(false)";
    return false;
  }
  return true;
}

void WidevineCdmHost::shutdown() {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->cdm) {
    impl_->cdm->Destroy();
    impl_->cdm = nullptr;
  }
  if (impl_->deinitFn) {
    impl_->deinitFn();
    impl_->deinitFn = nullptr;
  }
  if (impl_->dlHandle) {
    dlclose(impl_->dlHandle);
    impl_->dlHandle = nullptr;
  }
  impl_->initialized = false;
}

bool WidevineCdmHost::isInitialized() const { return impl_->initialized; }

std::string WidevineCdmHost::cdmVersion() const { return impl_->version; }

bool WidevineCdmHost::setServerCertificate(const std::vector<uint8_t>& certificate,
                                           std::string* errorOut) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->cdm || certificate.empty()) {
    if (errorOut) *errorOut = "CDM not initialized or empty certificate";
    return false;
  }

  impl_->resetPromise();
  impl_->cdm->SetServerCertificate(impl_->activePromiseId, certificate.data(),
                                   static_cast<uint32_t>(certificate.size()));
  if (impl_->promiseRejected) {
    if (errorOut) *errorOut = impl_->lastError;
    return false;
  }
  return impl_->promiseResolved;
}

bool WidevineCdmHost::createLicenseRequest(const std::vector<uint8_t>& psshBox,
                                           std::string* sessionIdOut,
                                           std::vector<uint8_t>* challengeOut,
                                           std::string* errorOut) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->cdm || psshBox.empty()) {
    if (errorOut) *errorOut = "CDM not initialized or empty PSSH";
    return false;
  }

  impl_->resetPromise();
  impl_->resolvedSessionId.clear();
  impl_->lastChallenge.clear();
  impl_->hasUsableKey = false;

  impl_->cdm->CreateSessionAndGenerateRequest(impl_->activePromiseId, cdm::kTemporary, cdm::kCenc,
                                              psshBox.data(),
                                              static_cast<uint32_t>(psshBox.size()));
  if (impl_->promiseRejected) {
    if (errorOut) *errorOut = impl_->lastError;
    return false;
  }
  if (impl_->resolvedSessionId.empty() || impl_->lastChallenge.empty()) {
    if (errorOut) *errorOut = "CDM did not emit sessionId or license challenge";
    return false;
  }
  if (sessionIdOut) *sessionIdOut = impl_->resolvedSessionId;
  if (challengeOut) *challengeOut = impl_->lastChallenge;
  return true;
}

bool WidevineCdmHost::updateSession(const std::string& sessionId,
                                    const std::vector<uint8_t>& licenseResponse,
                                    std::string* errorOut) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->cdm || sessionId.empty() || licenseResponse.empty()) {
    if (errorOut) *errorOut = "Invalid CDM session or empty license";
    return false;
  }

  impl_->resetPromise();
  impl_->cdm->UpdateSession(impl_->activePromiseId, sessionId.data(),
                            static_cast<uint32_t>(sessionId.size()), licenseResponse.data(),
                            static_cast<uint32_t>(licenseResponse.size()));
  if (impl_->promiseRejected) {
    if (errorOut) *errorOut = impl_->lastError;
    return false;
  }
  return impl_->promiseResolved;
}

void WidevineCdmHost::closeSession(const std::string& sessionId) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->cdm || sessionId.empty()) return;
  impl_->resetPromise();
  impl_->cdm->CloseSession(impl_->activePromiseId, sessionId.data(),
                           static_cast<uint32_t>(sessionId.size()));
}

bool WidevineCdmHost::decryptSample(const uint8_t* data,
                                    uint32_t size,
                                    Scheme scheme,
                                    const std::vector<uint8_t>& keyId,
                                    const std::vector<uint8_t>& iv,
                                    const std::vector<Subsample>& subsamples,
                                    uint32_t cryptByteBlock,
                                    uint32_t skipByteBlock,
                                    int64_t timestampUs,
                                    std::vector<uint8_t>* decryptedOut,
                                    std::string* errorOut,
                                    bool* keyMissingOut) {
  if (keyMissingOut) *keyMissingOut = false;
  if (!data || size == 0 || !decryptedOut) {
    if (errorOut) *errorOut = "Empty sample";
    return false;
  }

  if (scheme == Scheme::Unencrypted) {
    decryptedOut->assign(data, data + size);
    return true;
  }

  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->cdm) {
    if (errorOut) *errorOut = "CDM not ready";
    return false;
  }

  std::vector<cdm::SubsampleEntry> cdmSubsamples;
  cdmSubsamples.reserve(subsamples.size());
  for (const auto& s : subsamples) {
    cdmSubsamples.push_back({s.clearBytes, s.cipherBytes});
  }

  cdm::InputBuffer_2 input{};
  input.data = data;
  input.data_size = size;
  input.encryption_scheme =
      (scheme == Scheme::Cbcs) ? cdm::EncryptionScheme::kCbcs : cdm::EncryptionScheme::kCenc;
  input.key_id = keyId.empty() ? nullptr : keyId.data();
  input.key_id_size = static_cast<uint32_t>(keyId.size());
  input.iv = iv.empty() ? nullptr : iv.data();
  input.iv_size = static_cast<uint32_t>(iv.size());
  input.subsamples = cdmSubsamples.empty() ? nullptr : cdmSubsamples.data();
  input.num_subsamples = static_cast<uint32_t>(cdmSubsamples.size());
  input.pattern = {cryptByteBlock, skipByteBlock};
  input.timestamp = timestampUs;

  DecryptedBlockImpl output;
  const cdm::Status status = impl_->cdm->Decrypt(input, &output);
  if (status != cdm::kSuccess || !output.DecryptedBuffer()) {
    if (keyMissingOut) *keyMissingOut = (status == cdm::kNoKey);
    if (errorOut) {
      *errorOut = "CDM Decrypt failed with status " + std::to_string(status);
    }
    return false;
  }

  const uint32_t outSize = output.DecryptedBuffer()->Size();
  const uint8_t* outPtr = output.DecryptedBuffer()->Data();
  decryptedOut->assign(outPtr, outPtr + outSize);
  return true;
}

}  // namespace orchard
