using System.Buffers.Binary;
using System.IO.Compression;
using System.Net;
using System.Text;
using Azure.Storage.Blobs;
using CrashReader;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;

namespace MatchService.Tests;

public sealed class CrashTests : IDisposable
{
	const long Ann = 76561198000000001;
	static readonly Guid Build = new("0f8fad5b-d9cb-469f-a165-70867728950e");
	readonly string folder = Path.Combine(Path.GetTempPath(), $"sweepsnipe-crashes-{Guid.NewGuid():N}");

	public void Dispose()
	{
		if (Directory.Exists(folder))
		{
			Directory.Delete(folder, true);
		}
	}

	static byte[] Context(long? player = Ann) => Encoding.UTF8.GetBytes($"""
		<?xml version="1.0" encoding="UTF-8"?>
		<FGenericCrashContext>
		<RuntimeProperties>
		<ErrorMessage>Unhandled Exception: {'\u202e'}bad &amp; worse</ErrorMessage>
		<PCallStack>
		SweepSnipe-Win64-Shipping 0x00007ff600000000 + 1a2b3c
		KERNEL32 0x00007ffa00000000 + 2e8d7
		</PCallStack>
		</RuntimeProperties>
		<GameData>{(player is null ? "" : $"<SteamId>{player}</SteamId>")}</GameData>
		</FGenericCrashContext>
		""");

	/// <summary>A minidump with one module and nothing else.</summary>
	static byte[] Dump()
	{
		const int List = 48, Name = 200, Record = 300;
		var dump = new byte[400];
		void Number(int at, uint value) => BinaryPrimitives.WriteUInt32LittleEndian(dump.AsSpan(at), value);
		"MDMP"u8.CopyTo(dump);
		Number(8, 1);
		Number(12, 32);
		Number(32, 4);
		Number(40, List);
		Number(List, 1);
		Number(List + 4 + 20, Name);
		Number(List + 4 + 76, 25);
		Number(List + 4 + 80, Record);
		var path = Encoding.Unicode.GetBytes(@"C:\Games\SweepSnipe-Win64-Shipping.exe");
		Number(Name, (uint)path.Length);
		path.CopyTo(dump, Name + 4);
		"RSDS"u8.CopyTo(dump.AsSpan(Record));
		Build.ToByteArray().CopyTo(dump, Record + 4);
		Number(Record + 20, 7);
		return dump;
	}

	/// <summary>As FCrashUploadBase::CompressData writes it.</summary>
	static byte[] Sent(params (string Name, byte[] Data)[] files) => Packed(Unpacked(files));

	static byte[] Unpacked(params (string Name, byte[] Data)[] files)
	{
		var bytes = new List<byte>("CR1"u8.ToArray());
		void Number(int value) => bytes.AddRange(BitConverter.GetBytes(value));
		void Text(string text)
		{
			Number(260);
			bytes.AddRange(Encoding.ASCII.GetBytes(text.PadRight(260, '\0')));
		}
		Text("UECC-Windows-1");
		Text("UECC-Windows-1.uecrash");
		var size = bytes.Count;
		Number(0);
		Number(files.Length);
		for (var index = 0; index < files.Length; ++index)
		{
			Number(index);
			Text(files[index].Name);
			Number(files[index].Data.Length);
			bytes.AddRange(files[index].Data);
		}
		var all = bytes.ToArray();
		BitConverter.GetBytes(all.Length).CopyTo(all, size);
		return all;
	}

	static byte[] Packed(byte[] bytes)
	{
		using var packed = new MemoryStream();
		using (var stream = new ZLibStream(packed, CompressionLevel.Fastest))
		{
			stream.Write(bytes);
		}
		return packed.ToArray();
	}

	static byte[] Good(long? player = Ann) => Sent((CrashReport.ContextName, Context(player)), (CrashReport.DumpName, Dump()));

	HttpClient Create(params (string, string)[] settings) => new WebApplicationFactory<Program>().WithWebHostBuilder(web =>
	{
		foreach (var (key, value) in settings)
		{
			web.UseSetting(key, value);
		}
	}).CreateClient();

	static async Task<HttpStatusCode> PostAsync(HttpClient client, byte[] body) =>
		(await client.PostAsync("/crashes?AppID=CrashReporter&UserID=machine%7C%7Cwindows", new ByteArrayContent(body))).StatusCode;

	[Fact]
	public async Task KeepsAReportAsItCame()
	{
		var client = Create(("Crashes:Folder", folder));
		Assert.Equal(HttpStatusCode.NoContent, await PostAsync(client, Good()));
		var file = Assert.Single(Directory.GetFiles(folder));
		Assert.EndsWith(".uecrash", file);
		Assert.Equal(Good(), await File.ReadAllBytesAsync(file));
	}

	[Fact]
	public async Task WithoutStorageThereAreNone() => Assert.Equal(HttpStatusCode.NotFound, await PostAsync(Create(), Good()));

	[Fact]
	public async Task RefusesWhatIsntAReport()
	{
		var client = Create(("Crashes:Folder", folder), ("Limits:CrashesPerAddressPerHour", "100"));
		var good = Unpacked((CrashReport.ContextName, Context()));
		byte[][] bad =
		[
			[], [1, 2, 3], good, Packed([]), Packed(good[..^1]), Packed([.. good, 0]),
			Sent(), Sent((CrashReport.DumpName, Dump())),
			Sent((CrashReport.ContextName, Context()), ("../evil.txt", [1])), Sent((CrashReport.ContextName, Context()), ("..", [1])),
			Sent((CrashReport.ContextName, Context()), (CrashReport.ContextName, Context())),
			Sent([(CrashReport.ContextName, Context()), .. Enumerable.Range(0, 16).Select(index => ($"{index}.txt", new byte[1]))]),
			Packed(new byte[CrashReport.MaxUnpackedBytes + 1]), // 32 KB as sent.
		];
		foreach (var body in bad)
		{
			Assert.Equal(HttpStatusCode.BadRequest, await PostAsync(client, body));
		}
		Assert.Equal(HttpStatusCode.RequestEntityTooLarge, await PostAsync(client, new byte[CrashReport.MaxBytes + 1]));
		Assert.False(Directory.Exists(folder));
	}

	[Fact]
	public async Task SurvivesAnyDamage()
	{
		var good = Unpacked((CrashReport.ContextName, Context()), (CrashReport.DumpName, Dump()));
		var random = new Random(1);
		for (var round = 0; round < 3000; ++round)
		{
			var bytes = (byte[])good.Clone();
			for (var change = 0; change < 3; ++change)
			{
				bytes[random.Next(bytes.Length)] = (byte)random.Next(256);
			}
			try
			{
				CrashText.Describe(CrashReport.Read(Packed(bytes)), new SymbolStore(folder), folder);
			}
			catch (InvalidDataException)
			{
			}
		}
		await Task.CompletedTask;
	}

	[Fact]
	public async Task LimitsHowManyComeFromOnePlaceAndInADay()
	{
		var few = Create(("Crashes:Folder", folder), ("Limits:CrashesPerAddressPerHour", "2"));
		Assert.Equal(HttpStatusCode.NoContent, await PostAsync(few, Good()));
		Assert.Equal(HttpStatusCode.BadRequest, await PostAsync(few, [1])); // These count too.
		Assert.Equal(HttpStatusCode.TooManyRequests, await PostAsync(few, Good()));

		var day = Create(("Crashes:Folder", folder), ("Limits:CrashesPerDay", "1"));
		Assert.Equal(HttpStatusCode.BadRequest, await PostAsync(day, [1])); // These don't.
		Assert.Equal(HttpStatusCode.NoContent, await PostAsync(day, Good()));
		Assert.Equal(HttpStatusCode.TooManyRequests, await PostAsync(day, Good()));
	}

	[Fact]
	public void KnowsWhoseItIs()
	{
		Assert.Equal(Ann, CrashReport.Read(Good()).SteamId);
		Assert.Null(CrashReport.Read(Good(null)).SteamId);
		// As the engine writes it when a folder's name has other letters.
		var wide = Encoding.Unicode.GetPreamble().Concat(Encoding.Unicode.GetBytes($"<A>Zoë<SteamId>{Ann}</SteamId></A>")).ToArray();
		Assert.Equal(Ann, CrashReport.Read(Sent((CrashReport.ContextName, wide))).SteamId);
	}

	[Fact]
	public void ReadsTheStackAndTheBuild()
	{
		var report = CrashReport.Read(Good());
		Assert.Equal([new("SweepSnipe-Win64-Shipping", 0x1a2b3c), new("KERNEL32", 0x2e8d7)], CrashText.ReadStack(CrashText.ReadContext(report)));
		Assert.Equal(new BuildId(Build, 7), CrashText.ReadModules(report.Find(CrashReport.DumpName)!)["SweepSnipe-Win64-Shipping"]);
		var text = CrashText.Describe(report, new SymbolStore(folder), folder);
		Assert.Contains("bad & worse", text);
		Assert.DoesNotContain('\u202e', text);
		Assert.Contains("SweepSnipe-Win64-Shipping + 0x1a2b3c", text);
		Assert.Contains($"no symbols for SweepSnipe-Win64-Shipping {Build:N}-7", text);
	}

	static byte[] LinuxSymbolsOf(params (ulong Address, uint Line, string File, string Function)[] lines)
	{
		var (records, texts) = (new List<byte>(BitConverter.GetBytes(lines.Length)), new List<byte>());
		uint Text(string text)
		{
			var at = (uint)texts.Count;
			texts.AddRange(Encoding.UTF8.GetBytes(text + "\n"));
			return text.Length == 0 ? uint.MaxValue : at;
		}
		foreach (var (address, line, file, function) in lines)
		{
			records.AddRange([.. BitConverter.GetBytes(address), .. BitConverter.GetBytes(line), .. BitConverter.GetBytes(Text(file)), .. BitConverter.GetBytes(Text(function))]);
		}
		return [.. records, .. texts];
	}

	[Fact]
	public void ReadsALinuxServersLines()
	{
		var bytes = LinuxSymbolsOf((0x100, 10, "A.cpp", "First()"), (0x120, 11, "A.cpp", "First()"), (0x200, 0, "", "Second()"), (0x300, uint.MaxValue, "", ""));
		var symbols = new LinuxSymbols(bytes);
		Assert.Empty(symbols.Find(0xff));
		Assert.Equal([new SourceFrame("First()", "A.cpp", 10, false)], symbols.Find(0x11f));
		Assert.Equal([new SourceFrame("First()", "A.cpp", 11, false)], symbols.Find(0x120));
		Assert.Equal([new SourceFrame("Second()", null, 0, false)], symbols.Find(0x2ff));
		Assert.Empty(symbols.Find(0x300));
		Assert.Throws<InvalidDataException>(() => new LinuxSymbols(bytes[..50]));

		// Kept as build.ps1 does, and found by what the server says of itself.
		Directory.CreateDirectory(folder);
		var file = Path.Combine(folder, "SweepSnipeServer-Linux-Shipping.sym");
		File.WriteAllBytes(file, bytes);
		var store = new SymbolStore(Path.Combine(folder, "kept"));
		var id = store.KeepServer(file, "abc1234", "Shipping");
		var context = $"<A><PCallStack>\nSweepSnipeServer-Linux-Shipping 0x0000000000200000 + 110\n</PCallStack><GameData><ServerBuild>{id}</ServerBuild></GameData></A>";
		var text = CrashText.Describe(CrashReport.Read(Sent((CrashReport.ContextName, Encoding.UTF8.GetBytes(context)))), store, Path.Combine(folder, "unpacked"));
		Assert.Contains("abc1234 (Shipping)", text);
		Assert.Contains("First()  A.cpp:10", text);
		Assert.DoesNotContain("abc1234", CrashText.Describe(CrashReport.Read(Sent((CrashReport.ContextName, Encoding.UTF8.GetBytes(context.Replace(id, "../abc1234"))))), store, folder));
	}

	class AzuriteFactAttribute : FactAttribute
	{
		public AzuriteFactAttribute() => Skip = string.IsNullOrEmpty(DeletionFactAttribute.Storage) ? "Needs SWEEPSNIPE_TEST_STORAGE" : null;
	}

	[AzuriteFact]
	public async Task ListsThoseOfAPlayer()
	{
		var player = 76561190000000000 + Random.Shared.NextInt64(1_000_000_000);
		var store = BlobCrashStore.Open(new CrashOptions { ConnectionString = DeletionFactAttribute.Storage! }, null, TimeProvider.System);
		var sent = Good(player);
		var name = await store.AddAsync(sent, CrashReport.Read(sent), default);
		await store.AddAsync(Good(null), CrashReport.Read(Good(null)), default);
		var container = new BlobContainerClient(DeletionFactAttribute.Storage, BlobCrashStore.ContainerName);
		var mine = Assert.Single(await BlobCrashStore.ListAsync(container, player, default));
		Assert.Equal((name, sent.LongLength), (mine.Name, mine.Bytes));
		Assert.True((await BlobCrashStore.ListAsync(container, null, default)).Count >= 2);
	}
}
