using System.ComponentModel;
using System.Runtime.InteropServices;

namespace CrashReader;

/// <param name="IsInlined">The compiler put it into the function that comes after it.</param>
public record SourceFrame(string Function, string? File, int Line, bool IsInlined);

/// <summary>Functions and lines of a build, from its .pdb alone, with Windows' dbghelp.dll.</summary>
public sealed class Symbols : IDisposable
{
	/// <summary>Any address does: what's asked for is relative to it.</summary>
	const ulong Base = 0x140000000;
	const int MaxName = 1024;
	const uint UndecoratedNames = 0x2, LoadLines = 0x10, FailCriticalErrors = 0x200, ExactSymbols = 0x400;

	readonly nint session = Random.Shared.Next(1, int.MaxValue);

	public Symbols(string pdb)
	{
		SymSetOptions(UndecoratedNames | LoadLines | FailCriticalErrors | ExactSymbols);
		// No search path, so it never looks anywhere else.
		Check(SymInitializeW(session, Path.GetDirectoryName(Path.GetFullPath(pdb))!, false));
		var size = (uint)Math.Min(new FileInfo(pdb).Length, int.MaxValue);
		Check(SymLoadModuleExW(session, 0, Path.GetFullPath(pdb), null, Base, size, 0, 0) != 0);
	}

	public void Dispose() => SymCleanup(session);

	/// <summary>What was running there: first the innermost of the functions that were inlined, last the one they're in.</summary>
	public IReadOnlyList<SourceFrame> Find(ulong offset)
	{
		var address = Base + offset;
		var inlined = SymAddrIncludeInlineTrace(session, address);
		uint context = 0, index = 0;
		if (inlined > 0 && !SymQueryInlineTrace(session, address, 0, address, address, out context, out index))
		{
			inlined = 0;
		}
		var frames = new List<SourceFrame>();
		for (uint level = 0; level <= inlined; ++level)
		{
			var isInlined = level < inlined;
			// The function itself comes after those in it, and has no context of its own.
			var (name, file, line) = Read(address, inlined > 0 ? context + level : 0);
			if (name is not null)
			{
				frames.Add(new SourceFrame(name, file, line, isInlined));
			}
		}
		return frames;
	}

	(string? Name, string? File, int Line) Read(ulong address, uint context)
	{
		var symbol = Marshal.AllocHGlobal(Marshal.SizeOf<SymbolInfo>() + MaxName * sizeof(char));
		try
		{
			Marshal.StructureToPtr(new SymbolInfo { SizeOfStruct = 88, MaxNameLen = MaxName }, symbol, false);
			var name = SymFromInlineContextW(session, address, context, out _, symbol)
				? Marshal.PtrToStringUni(symbol + (int)Marshal.OffsetOf<SymbolInfo>(nameof(SymbolInfo.Name))) : null;
			var line = new LineInfo { SizeOfStruct = (uint)Marshal.SizeOf<LineInfo>() };
			return SymGetLineFromInlineContextW(session, address, context, 0, out _, ref line) ? (name, Marshal.PtrToStringUni(line.FileName), (int)line.LineNumber) : (name, null, 0);
		}
		finally
		{
			Marshal.FreeHGlobal(symbol);
		}
	}

	/// <summary>The ID in a .pdb, which the program it's of has too.</summary>
	public static Guid ReadId(string pdb)
	{
		var info = new IndexInfo { SizeOfStruct = (uint)Marshal.SizeOf<IndexInfo>() };
		Check(SymSrvGetFileIndexInfoW(Path.GetFullPath(pdb), ref info, 0));
		return info.Guid;
	}

	static void Check(bool worked)
	{
		if (!worked)
		{
			throw new Win32Exception();
		}
	}

	[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
	struct SymbolInfo
	{
		public uint SizeOfStruct, TypeIndex;
		public ulong Reserved1, Reserved2;
		public uint Index, Size;
		public ulong ModBase;
		public uint Flags;
		public ulong Value, Address;
		public uint Register, Scope, Tag, NameLen, MaxNameLen;
		public char Name;
	}

	[StructLayout(LayoutKind.Sequential)]
	struct LineInfo
	{
		public uint SizeOfStruct;
		public nint Key;
		public uint LineNumber;
		public nint FileName;
		public ulong Address;
	}

	[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
	struct IndexInfo
	{
		public uint SizeOfStruct;
		[MarshalAs(UnmanagedType.ByValTStr, SizeConst = 261)] public string File;
		public int Stripped;
		public uint TimeDateStamp, Size;
		[MarshalAs(UnmanagedType.ByValTStr, SizeConst = 261)] public string DbgFile;
		[MarshalAs(UnmanagedType.ByValTStr, SizeConst = 261)] public string PdbFile;
		public Guid Guid;
		public uint Sig, Age;
	}

	const string Library = "dbghelp.dll";
	[DllImport(Library)] static extern uint SymSetOptions(uint options);
	[DllImport(Library, SetLastError = true, CharSet = CharSet.Unicode)] static extern bool SymInitializeW(nint process, string path, bool invade);
	[DllImport(Library)] static extern bool SymCleanup(nint process);
	[DllImport(Library, SetLastError = true, CharSet = CharSet.Unicode)]
	static extern ulong SymLoadModuleExW(nint process, nint file, string image, string? module, ulong address, uint size, nint data, uint flags);
	[DllImport(Library)] static extern uint SymAddrIncludeInlineTrace(nint process, ulong address);
	[DllImport(Library, SetLastError = true)]
	static extern bool SymQueryInlineTrace(nint process, ulong start, uint startContext, ulong startReturn, ulong current, out uint context, out uint index);
	[DllImport(Library, SetLastError = true)] static extern bool SymFromInlineContextW(nint process, ulong address, uint context, out ulong offset, nint symbol);
	[DllImport(Library, SetLastError = true)]
	static extern bool SymGetLineFromInlineContextW(nint process, ulong address, uint context, ulong module, out uint offset, ref LineInfo line);
	[DllImport(Library, SetLastError = true, CharSet = CharSet.Unicode)] static extern bool SymSrvGetFileIndexInfoW(string file, ref IndexInfo info, uint flags);
}
