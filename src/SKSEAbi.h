#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace skse
{
	inline constexpr uint32_t MakeVersion(
		uint32_t a_major,
		uint32_t a_minor,
		uint32_t a_patch,
		uint32_t a_build = 0) noexcept
	{
		return ((a_major & 0xFFu) << 24) |
		       ((a_minor & 0xFFu) << 16) |
		       ((a_patch & 0xFFFu) << 4) |
		       (a_build & 0xFu);
	}

	inline constexpr uint32_t kPluginVersion = MakeVersion(3, 10, 0, 0);
	static_assert(kPluginVersion == 0x030A0000u, "Plugin version v3.10.0 must equal 0x030A0000");

	struct SKSEPluginVersionData
	{
		enum VersionIndependenceEx : uint32_t
		{
			kExNone = 0,
			kNoStructUse = 1u << 0,
		};

		enum VersionIndependence : uint32_t
		{
			kNone = 0,
			kAddressLibraryPostAE = 1u << 0,
			kSignatureScanning = 1u << 1,
			kStructsPost629 = 1u << 2,
		};

		uint32_t dataVersion = 1;                       // +0
		uint32_t pluginVersion = kPluginVersion;        // +4
		char name[256]{};                               // +8
		char author[256]{};                             // +264
		char supportEmail[252]{};                       // +520
		uint32_t versionIndependenceEx = kNoStructUse;  // +772
		uint32_t versionIndependence = kAddressLibraryPostAE;  // +776
		uint32_t compatibleVersions[16]{};              // +780
		uint32_t seVersionRequired = 0;                 // +844

		template <std::size_t N>
		static constexpr void CopyField(char (&a_dst)[N], const char* a_src) noexcept
		{
			std::size_t i = 0;
			if (a_src) {
				while (i + 1 < N && a_src[i] != '\0') {
					a_dst[i] = a_src[i];
					++i;
				}
			}
			while (i < N) {
				a_dst[i] = '\0';
				++i;
			}
		}

		constexpr void SetName(const char* a_name) noexcept { CopyField(name, a_name); }
		constexpr void SetAuthor(const char* a_author) noexcept { CopyField(author, a_author); }
		constexpr void SetSupportEmail(const char* a_email) noexcept { CopyField(supportEmail, a_email); }
	};

	static_assert(offsetof(SKSEPluginVersionData, dataVersion) == 0, "dataVersion offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, pluginVersion) == 4, "pluginVersion offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, name) == 8, "name offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, author) == 264, "author offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, supportEmail) == 520, "supportEmail offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, versionIndependenceEx) == 772, "versionIndependenceEx offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, versionIndependence) == 776, "versionIndependence offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, compatibleVersions) == 780, "compatibleVersions offset mismatch");
	static_assert(offsetof(SKSEPluginVersionData, seVersionRequired) == 844, "seVersionRequired offset mismatch");
	static_assert(sizeof(SKSEPluginVersionData) == 848, "SKSEPluginVersionData size mismatch");

	struct SKSELoadInterface
	{
		enum InterfaceId : uint32_t
		{
			kInvalid = 0,
			kMessaging = 5,
		};

		uint32_t skseVersion;
		uint32_t runtimeVersion;
		uint32_t editorVersion;
		uint32_t isEditor;
		void* (*QueryInterface)(uint32_t a_id);
		uint32_t (*GetPluginHandle)();
		uint32_t (*GetReleaseIndex)();
		const void* (*GetPluginInfo)(const char* a_name);
	};

	static_assert(offsetof(SKSELoadInterface, skseVersion) == 0, "skseVersion offset mismatch");
	static_assert(offsetof(SKSELoadInterface, runtimeVersion) == 4, "runtimeVersion offset mismatch");
	static_assert(offsetof(SKSELoadInterface, editorVersion) == 8, "editorVersion offset mismatch");
	static_assert(offsetof(SKSELoadInterface, isEditor) == 12, "isEditor offset mismatch");
	static_assert(offsetof(SKSELoadInterface, QueryInterface) == 16, "QueryInterface offset mismatch");
	static_assert(offsetof(SKSELoadInterface, GetPluginHandle) == 24, "GetPluginHandle offset mismatch");
	static_assert(offsetof(SKSELoadInterface, GetReleaseIndex) == 32, "GetReleaseIndex offset mismatch");
	static_assert(offsetof(SKSELoadInterface, GetPluginInfo) == 40, "GetPluginInfo offset mismatch");

	struct SKSEMessagingInterface
	{
		enum MessageType : uint32_t
		{
			kPostLoad = 0,
			kPostPostLoad = 1,
			kInputLoaded = 6,
			kDataLoaded = 8,
		};

		struct Message
		{
			const char* sender;
			uint32_t type;
			uint32_t dataLen;
			void* data;
		};

		using EventCallback = void(Message* a_msg);

		uint32_t interfaceVersion;
		bool (*RegisterListener)(uint32_t a_listener, const char* a_sender, EventCallback* a_handler);
		bool (*Dispatch)(uint32_t a_sender, uint32_t a_messageType, void* a_data, uint32_t a_dataLen, const char* a_receiver);
	};

	static_assert(offsetof(SKSEMessagingInterface, interfaceVersion) == 0, "interfaceVersion offset mismatch");
	static_assert(offsetof(SKSEMessagingInterface, RegisterListener) == 8, "RegisterListener offset mismatch");
	static_assert(offsetof(SKSEMessagingInterface, Dispatch) == 16, "Dispatch offset mismatch");
	static_assert(offsetof(SKSEMessagingInterface::Message, sender) == 0, "Message::sender offset mismatch");
	static_assert(offsetof(SKSEMessagingInterface::Message, type) == 8, "Message::type offset mismatch");
	static_assert(offsetof(SKSEMessagingInterface::Message, dataLen) == 12, "Message::dataLen offset mismatch");
	static_assert(offsetof(SKSEMessagingInterface::Message, data) == 16, "Message::data offset mismatch");
}  // namespace skse
