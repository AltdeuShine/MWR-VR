#pragma once

#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>
#include <stdexcept>
#include <vector>
#include <lz4.h>
#include <zlib.h>

namespace gfl_models
{
	// H1/PC on Windows. GFL stores one zlib stream; the stock VR host expects
	// independently compressed, four-byte-aligned native LZ4 blocks.
#pragma pack(push, 1)
	struct zone_header
	{
		char magic[8];
		std::uint32_t version;
		std::uint8_t flags, codec, pointer_size, field_size;
		std::uint32_t external_files[3];
		std::uint64_t size, size_without_external_files;
	};
#pragma pack(pop)
	static_assert(sizeof(zone_header) == 44);

	inline void convert_zone(std::istream& source, std::ostream& output,
		const std::uint64_t input_size, const std::uint64_t expected_decoded_size)
	{
		zone_header header{};
		source.read(reinterpret_cast<char*>(&header), sizeof(header));
		if (!source || std::memcmp(header.magic, "S1ffu100", 8) || header.version != 66 ||
			header.flags != 1 || header.codec != 1 || header.pointer_size != 8 || header.field_size != 4 ||
			header.external_files[0] || header.external_files[1] || header.external_files[2] ||
			header.size != input_size || header.size_without_external_files != input_size)
			throw std::runtime_error("GFL: expected an H1 zlib model fastfile without external images.");

		header.codec = 4;
		constexpr std::uint32_t block_format = 0x04010000;
		output.write(reinterpret_cast<const char*>(&header), sizeof(header));
		output.write(reinterpret_cast<const char*>(&expected_decoded_size), sizeof(expected_decoded_size));
		output.write(reinterpret_cast<const char*>(&block_format), sizeof(block_format));

		constexpr unsigned block_size = 65536;
		std::vector<unsigned char> input(block_size), raw(block_size);
		std::vector<char> encoded(LZ4_compressBound(block_size));
		z_stream decoder{};
		if (inflateInit(&decoder) != Z_OK) throw std::runtime_error("GFL: cannot initialize zlib.");
		struct inflater_cleanup
		{
			z_stream& decoder;
			~inflater_cleanup() { inflateEnd(&decoder); }
		} cleanup{decoder};
		decoder.next_out = raw.data();
		decoder.avail_out = block_size;
		std::uint64_t decoded_size = 0;
		int result;
		do
		{
			if (!decoder.avail_in)
			{
				source.read(reinterpret_cast<char*>(input.data()), input.size());
				decoder.avail_in = static_cast<unsigned>(source.gcount());
				decoder.next_in = input.data();
			}
			result = inflate(&decoder, Z_NO_FLUSH);
			if (result != Z_OK && result != Z_STREAM_END)
				throw std::runtime_error("GFL: invalid or incomplete model stream.");
			if (!decoder.avail_out || result == Z_STREAM_END)
			{
				const std::uint32_t count = block_size - decoder.avail_out;
				decoded_size += count;
				if (decoded_size > expected_decoded_size)
					throw std::runtime_error("GFL: model stream exceeds its expected size.");
				if (count)
				{
					const int packed = LZ4_compress_default(reinterpret_cast<const char*>(raw.data()),
						encoded.data(), static_cast<int>(count), static_cast<int>(encoded.size()));
					if (!packed) throw std::runtime_error("GFL: cannot encode model block.");
					output.write(reinterpret_cast<const char*>(&packed), sizeof(packed));
					output.write(reinterpret_cast<const char*>(&count), sizeof(count));
					output.write(encoded.data(), packed);
					output.write("\0\0\0", (4 - packed % 4) % 4);
					if (!output) throw std::runtime_error("GFL: cannot write the model cache. Check free space and permissions.");
				}
				decoder.next_out = raw.data();
				decoder.avail_out = block_size;
			}
		} while (result != Z_STREAM_END);
		if (decoded_size != expected_decoded_size || decoder.avail_in || source.bad() ||
			source.peek() != std::istream::traits_type::eof())
			throw std::runtime_error("GFL: model stream has an unexpected length.");

		header.size = header.size_without_external_files = static_cast<std::uint64_t>(output.tellp());
		output.seekp(0);
		output.write(reinterpret_cast<const char*>(&header), sizeof(header));
		if (!output) throw std::runtime_error("GFL: cannot finalize the model cache.");
	}
}
