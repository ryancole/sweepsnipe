using System.Buffers.Binary;
using System.Text;

namespace CrashReader;

/// <summary>
/// Functions and lines of a Linux build, from the .sym the engine makes of it: where each line starts, sorted, then their texts. See
/// FUnixPlatformStackWalk::ProgramCounterToSymbolInfo in the engine. It doesn't say what was inlined.
/// </summary>
public sealed class LinuxSymbols : ISymbols
{
	const int HeaderSize = 4, RecordSize = 20;
	readonly byte[] bytes;
	readonly int count;

	public LinuxSymbols(string file) : this(File.ReadAllBytes(file)) { }

	public LinuxSymbols(byte[] bytes)
	{
		this.bytes = bytes;
		count = bytes.Length < HeaderSize ? 0 : BinaryPrimitives.ReadInt32LittleEndian(bytes);
		if (count <= 0 || HeaderSize + (long)count * RecordSize > bytes.Length)
		{
			throw new InvalidDataException("Those aren't Linux symbols.");
		}
	}

	public void Dispose() { }

	ulong AddressOf(int record) => BinaryPrimitives.ReadUInt64LittleEndian(bytes.AsSpan(HeaderSize + record * RecordSize));
	uint Field(int record, int at) => BinaryPrimitives.ReadUInt32LittleEndian(bytes.AsSpan(HeaderSize + record * RecordSize + at));

	string? TextAt(uint offset)
	{
		var start = HeaderSize + (long)count * RecordSize + offset;
		if (offset == uint.MaxValue || start >= bytes.Length)
		{
			return null;
		}
		var rest = bytes.AsSpan((int)start);
		var end = rest.IndexOf((byte)'\n');
		return Encoding.UTF8.GetString(end < 0 ? rest : rest[..end]);
	}

	public IReadOnlyList<SourceFrame> Find(ulong offset)
	{
		// The last line that starts at or before it.
		var (low, high) = (0, count - 1);
		while (low < high)
		{
			var middle = (low + high + 1) / 2;
			if (AddressOf(middle) <= offset)
			{
				low = middle;
			}
			else
			{
				high = middle - 1;
			}
		}
		// The last record only says where the program ends.
		if (AddressOf(low) > offset || low == count - 1 || TextAt(Field(low, 16)) is not { Length: > 0 } function)
		{
			return [];
		}
		var line = Field(low, 8);
		return [new SourceFrame(function, TextAt(Field(low, 12)), line is 0 or uint.MaxValue ? 0 : (int)line, false)];
	}
}
