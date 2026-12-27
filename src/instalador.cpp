// Instalador do Alerta de Áudio. Copia o plugin para a pasta de plugins do OBS.
// Opções: /destino <pasta>  /silencioso  /remover
#define UNICODE
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <string>
namespace fs = std::filesystem;

static const wchar_t *TITULO = L"Alerta de Áudio para OBS";
static bool silencioso = false;

static int avisar(const std::wstring &t, UINT tipo)
{
	return silencioso ? IDYES : MessageBoxW(nullptr, t.c_str(), TITULO, tipo);
}

static int versaoObs()
{
	wchar_t pasta[MAX_PATH];
	DWORD n;
	std::wstring exe;
	for (DWORD vista : {RRF_SUBKEY_WOW6432KEY, RRF_SUBKEY_WOW6464KEY}) {
		n = sizeof(pasta);
		if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OBS Studio", nullptr, RRF_RT_REG_SZ | vista, nullptr, pasta, &n) == ERROR_SUCCESS)
			exe = std::wstring(pasta) + L"\\bin\\64bit\\obs64.exe";
	}
	if (exe.empty())
		exe = L"C:\\Program Files\\obs-studio\\bin\\64bit\\obs64.exe";
	DWORD tam = GetFileVersionInfoSizeW(exe.c_str(), nullptr);
	if (!tam)
		return 0;
	std::string b(tam, 0);
	VS_FIXEDFILEINFO *i;
	UINT l;
	if (!GetFileVersionInfoW(exe.c_str(), 0, tam, b.data()) || !VerQueryValueW(b.data(), L"\\", (void **)&i, &l))
		return 0;
	return HIWORD(i->dwFileVersionMS);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	int argc;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	bool remover = false, elevado = false;
	fs::path base;
	for (int i = 1; i < argc; i++) {
		std::wstring a = argv[i];
		if (a == L"/silencioso") silencioso = true;
		else if (a == L"/remover") remover = true;
		else if (a == L"/elevado") elevado = true;
		else if (a == L"/destino" && i + 1 < argc) base = argv[++i];
	}
	if (base.empty()) {
		PWSTR p;
		if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &p)))
			return 1;
		base = fs::path(p) / L"obs-studio" / L"plugins";
		CoTaskMemFree(p);
	}
	const fs::path pasta = base / L"alerta-de-audio", dll = pasta / L"alerta-de-audio.dll";
	std::error_code e;

	if (!elevado && !silencioso) {
		if (fs::exists(dll, e)) {
			int r = MessageBoxW(nullptr, L"O Alerta de Áudio já está instalado.\n\nSim: atualizar ou instalar de novo\nNão: remover do OBS", TITULO,
					    MB_YESNOCANCEL | MB_ICONQUESTION);
			if (r == IDCANCEL) return 0;
			remover = r == IDNO;
		} else if (MessageBoxW(nullptr, L"Instalar o painel Alerta de Áudio no OBS?", TITULO, MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
			return 0;
		if (!remover) {
			int v = versaoObs();
			if (v < 33 && avisar(v ? L"Este plugin precisa do OBS 33 ou mais novo, e o seu é mais antigo. Instalar mesmo assim?"
					       : L"Não encontrei o OBS neste computador. O plugin precisa do OBS 33 ou mais novo. Instalar mesmo assim?",
					     MB_YESNO | MB_ICONWARNING) != IDYES)
				return 0;
		}
	}

	bool ok;
	DWORD erro = 0;
	if (remover) {
		ok = !fs::exists(dll, e) || DeleteFileW(dll.c_str());
		erro = ok ? 0 : GetLastError();
		if (ok) fs::remove(pasta, e);
	} else {
		fs::create_directories(pasta, e);
		HRSRC r = FindResourceW(nullptr, L"PLUGIN", RT_RCDATA);
		HANDLE f = CreateFileW(dll.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		ok = f != INVALID_HANDLE_VALUE;
		erro = ok ? 0 : GetLastError();
		if (ok) {
			DWORD n = 0, total = SizeofResource(nullptr, r);
			ok = WriteFile(f, LockResource(LoadResource(nullptr, r)), total, &n, nullptr) && n == total;
			erro = ok ? 0 : GetLastError();
			CloseHandle(f);
		}
	}

	// Sem permissão: tenta de novo como administrador.
	if (!ok && !elevado && !silencioso && (erro == ERROR_ACCESS_DENIED || erro == ERROR_PATH_NOT_FOUND)) {
		wchar_t eu[MAX_PATH];
		GetModuleFileNameW(nullptr, eu, MAX_PATH);
		std::wstring args = L"/elevado /destino \"" + base.wstring() + L"\"" + (remover ? L" /remover" : L"");
		if ((INT_PTR)ShellExecuteW(nullptr, L"runas", eu, args.c_str(), nullptr, SW_SHOW) > 32)
			return 0;
	}
	if (!ok) {
		avisar(L"Não deu certo. Feche o OBS e tente de novo.\n\nCódigo do erro: " + std::to_wstring(erro), MB_ICONERROR);
		return 1;
	}
	avisar(remover ? L"Plugin removido. Reinicie o OBS."
		       : L"Plugin instalado!\n\nReinicie o OBS e abra o menu Painéis > Alerta de Áudio.", MB_ICONINFORMATION);
	return 0;
}
