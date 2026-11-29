#include "component/gfl_model_zone.hpp"
#include <algorithm>
#include <sstream>
#include <string>

namespace
{
	void check(bool value)
	{
		if (!value) throw std::runtime_error("GFL model-zone regression");
	}

	std::string source_zone(const std::string& raw)
	{
		uLongf size = compressBound(static_cast<uLong>(raw.size()));
		std::string stream(size, 0);
		check(compress(reinterpret_cast<Bytef*>(stream.data()), &size,
			reinterpret_cast<const Bytef*>(raw.data()), static_cast<uLong>(raw.size())) == Z_OK);
		const auto length = sizeof(gfl_models::zone_header) + size;
		gfl_models::zone_header header{{'S','1','f','f','u','1','0','0'}, 66, 1, 1, 8, 4, {}, length, length};
		return std::string(reinterpret_cast<const char*>(&header), sizeof(header)) + stream.substr(0, size);
	}

	std::string convert(const std::string& zone, size_t expected)
	{
		std::istringstream input(zone);
		std::ostringstream output;
		gfl_models::convert_zone(input, output, zone.size(), expected);
		return output.str();
	}

	template<typename T>
	T read(std::istream& input)
	{
		T value{};
		input.read(reinterpret_cast<char*>(&value), sizeof(value));
		check(input.good());
		return value;
	}

	void round_trip(size_t size)
	{
		std::string raw(size, 0);
		for (size_t i = 0; i < size; ++i) raw[i] = static_cast<char>((i * 13 + i / 4096) & 255);
		const auto encoded = convert(source_zone(raw), raw.size());
		std::istringstream input(encoded);
		const auto header = read<gfl_models::zone_header>(input);
		check(header.codec == 4 && header.size == encoded.size() && header.size_without_external_files == header.size);
		check(read<std::uint64_t>(input) == size && read<std::uint32_t>(input) == 0x04010000);
		size_t offset = 0;
		while (offset < size)
		{
			const auto packed = read<int>(input);
			const auto count = read<int>(input);
			check(count == static_cast<int>(std::min(size_t{65536}, size - offset)) &&
				packed > 0 && packed <= LZ4_compressBound(count));
			std::string data(packed, 0), decoded(count, 0);
			input.read(data.data(), packed);
			check(LZ4_decompress_safe(data.data(), decoded.data(), packed, count) == count);
			check(raw.compare(offset, count, decoded) == 0);
			for (int i = 0; i < (4 - packed % 4) % 4; ++i) check(input.get() == 0);
			offset += count;
		}
		check(input.peek() == std::istream::traits_type::eof());
	}

	void rejects(const std::string& zone, size_t expected)
	{
		try { convert(zone, expected); }
		catch (const std::runtime_error&) { return; }
		throw std::runtime_error("Invalid GFL model stream accepted");
	}
}

int main()
{
	round_trip(65536);
	round_trip(2 * 65536 + 7);
	auto zone = source_zone("payload");
	rejects(zone, 6);
	rejects(zone, 8);
	zone.back() ^= 1;
	rejects(zone, 7);
	zone.pop_back();
	rejects(zone, 7);
}
