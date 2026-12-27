// Alerta de Áudio: painel do OBS que avisa quando uma fonte de áudio falha.
// Licença: GPL v2 ou posterior (ver LICENSE).
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QCheckBox>
#include <QDockWidget>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidgetAction>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

OBS_DECLARE_MODULE()
MODULE_EXPORT const char *obs_module_name(void) { return "Alerta de Áudio"; }
MODULE_EXPORT const char *obs_module_description(void) { return "Avisa quando uma fonte de áudio fica sem som, muda ou estourando."; }

namespace {

constexpr const char *ID = "alerta-de-audio";
constexpr float NADA = -100.0f;

qint64 agoraMs() { return qint64(os_gettime_ns() / 1000000); }

// Guarda o maior nível recebido da thread de áudio até a tela ler.
struct Pico {
	std::atomic<float> v{NADA};
	void juntar(const float *canais)
	{
		float m = NADA;
		for (int i = 0; i < MAX_AUDIO_CHANNELS; i++)
			if (std::isfinite(canais[i]) && canais[i] > m)
				m = canais[i];
		float atual = v.load();
		while (m > atual && !v.compare_exchange_weak(atual, m)) {}
	}
	float ler() { return v.exchange(NADA); }
};

// Não muda o valor sem querer ao rolar o painel.
class Numero : public QSpinBox {
public:
	Numero(int min, int max, int valor, const QString &sufixo)
	{
		setRange(min, max);
		setValue(valor);
		setSuffix(sufixo);
		setFocusPolicy(Qt::StrongFocus);
	}
	void wheelEvent(QWheelEvent *e) override { e->ignore(); }
};

struct Vigia {
	bool ligado = false;
	int segundos = 15;
	QSet<QString> cenas; // UUIDs; vazio = todas as cenas
};

struct Fonte {
	QString nome;
	Vigia cfg;
	bool existe = true, ativa = false, mudo = false, emAlerta = false;
	bool valia = false;  // a regra de cena valia na última leitura
	bool oculta = false; // alerta dispensado na faixa
	float nivel = NADA, bruto = NADA;
	qint64 ultimoSom = agoraMs();
	std::deque<qint64> estouros;

	Pico pico, picoBruto;
	obs_volmeter_t *medidor = nullptr;

	QFrame *caixa = nullptr;
	QCheckBox *marcar = nullptr;
	QProgressBar *barra = nullptr;
	QLabel *estado = nullptr;
	QPushButton *botaoCenas = nullptr;

	static void medir(void *p, const float *, const float *peak, const float *input)
	{
		auto *f = static_cast<Fonte *>(p);
		f->pico.juntar(peak);
		f->picoBruto.juntar(input);
	}
	void soltar()
	{
		if (!medidor)
			return;
		obs_volmeter_remove_callback(medidor, medir, this);
		obs_volmeter_destroy(medidor);
		medidor = nullptr;
	}
	void ligar(obs_source_t *s)
	{
		if (medidor)
			return;
		medidor = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(medidor, medir, this);
		obs_volmeter_attach_source(medidor, s);
	}
	~Fonte()
	{
		soltar();
		delete caixa;
	}
};

// Faixa que fica por cima das outras janelas, sem roubar o foco.
class Faixa : public QWidget {
	QLabel *texto;
	QString estilo;
	int tentativas = 0;

public:
	QPushButton *pausar, *ocultar;

	Faixa() : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
	{
		setWindowTitle("Alerta de Áudio - faixa");
		setAttribute(Qt::WA_ShowWithoutActivating);
		setAttribute(Qt::WA_StyledBackground);
		setAttribute(Qt::WA_QuitOnClose, false);
		texto = new QLabel;
		texto->setTextFormat(Qt::PlainText);
		texto->setWordWrap(true);
		pausar = new QPushButton("Pausar 5 min");
		ocultar = new QPushButton("Ocultar");
		auto *h = new QHBoxLayout(this);
		h->setContentsMargins(20, 14, 14, 14);
		h->setSpacing(10);
		h->addWidget(texto, 1);
		h->addWidget(pausar);
		h->addWidget(ocultar);
	}
	// Deixa a faixa fora de capturas de tela, inclusive a do OBS. O OBS redefine isso
	// ao abrir janelas, então é preciso conferir sempre. Devolve true se já estava certo.
	bool proteger()
	{
#ifdef MOSTRAR_NA_CAPTURA
		return true;
#else
		HWND h = reinterpret_cast<HWND>(winId());
		DWORD atual = 0;
		if (GetWindowDisplayAffinity(h, &atual) && atual == WDA_EXCLUDEFROMCAPTURE)
			return true;
		SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE);
		return false;
#endif
	}
	void avisar(const QString &t, const QString &cor, QScreen *tela)
	{
		QString e = "Faixa, QWidget { background: " + cor + "; } QLabel { color: white; font-size: 22px; font-weight: bold; }"
			    " QPushButton { color: white; background: #3a0c0c; border: 1px solid #ffffff; border-radius: 4px; padding: 8px 12px; font-size: 14px; }"
			    " QPushButton:hover { background: #5c1616; }";
		if (e != estilo)
			setStyleSheet(estilo = e);
		if (texto->text() != t)
			texto->setText(t);
		const QRect area = tela->availableGeometry();
		const int largura = std::min(900, area.width() * 8 / 10);
		const int altura = std::max(layout()->heightForWidth(largura), layout()->minimumSize().height());
		const QRect lugar(area.x() + (area.width() - largura) / 2, area.y() + 8, largura, altura);
		if (geometry() != lugar)
			setGeometry(lugar);
		if (!isVisible()) {
			// Abre transparente e só aparece depois de confirmar a proteção.
			tentativas = 0;
			setWindowOpacity(0);
			show();
			raise();
			proteger();
		} else if (proteger() || ++tentativas == 5) {
			// Se o Windows não permitir a proteção, o alerta aparece mesmo assim.
			if (windowOpacity() < 1)
				setWindowOpacity(1);
		}
	}
};

class Painel : public QWidget {
	std::map<QString, std::unique_ptr<Fonte>> fontes; // UUID -> fonte
	int limite = -50;
	bool soAoVivo = false, bipe = false, usarFaixa = true, vigiandoAntes = false, encerrado = false;
	qint64 pausaAte = 0, ultimoBipe = 0;
	QString estiloAviso;

	QLabel *aviso;
	QPushButton *pausar;
	QVBoxLayout *lista;
	QCheckBox *cxAoVivo, *cxBipe, *cxFaixa;
	QMainWindow *janela;
	std::unique_ptr<Faixa> faixa;
	std::vector<std::pair<QString, QString>> cenas; // UUID e nome
	QString cenaAtual;
	Numero *cxLimite;
	QTimer timer;

	Fonte &fonte(const QString &uuid, const QString &nome, Vigia cfg = {})
	{
		auto &p = fontes[uuid];
		if (p)
			return *p;
		p = std::make_unique<Fonte>();
		Fonte *f = p.get();
		f->nome = nome;
		f->cfg = cfg;
		f->caixa = new QFrame;
		auto *v = new QVBoxLayout(f->caixa);
		v->setContentsMargins(0, 6, 0, 6);
		f->marcar = new QCheckBox;
		f->marcar->setChecked(cfg.ligado);
		f->barra = new QProgressBar;
		f->barra->setRange(0, 60);
		f->barra->setTextVisible(false);
		f->barra->setFixedHeight(8);
		f->estado = new QLabel;
		f->estado->setWordWrap(true);
		auto *tempo = new Numero(3, 600, cfg.segundos, " s");
		tempo->setAccessibleName("Avisar após");
		auto *h = new QHBoxLayout;
		h->addWidget(f->estado, 1);
		h->addWidget(new QLabel("Avisar após"));
		h->addWidget(tempo);
		v->addWidget(f->marcar);
		v->addWidget(f->barra);
		v->addLayout(h);
		f->botaoCenas = new QPushButton;
		v->addWidget(f->botaoCenas);
		connect(f->botaoCenas, &QPushButton::clicked, this, [this, uuid] { escolherCenas(uuid); });
		lista->addWidget(f->caixa);
		connect(f->marcar, &QCheckBox::toggled, this, [f](bool on) {
			f->cfg.ligado = on;
			f->ultimoSom = agoraMs();
			obs_frontend_save();
		});
		connect(tempo, &QSpinBox::editingFinished, this, [f, tempo] {
			f->cfg.segundos = tempo->value();
			obs_frontend_save();
		});
		return *f;
	}

	// Cenas escolhidas que ainda existem. Se todas foram apagadas, vale para todas:
	// melhor um alerta a mais do que uma fonte sem vigilância.
	QSet<QString> cenasValidas(const Fonte &f) const
	{
		QSet<QString> r;
		for (auto &[uuid, _] : cenas)
			if (f.cfg.cenas.contains(uuid))
				r.insert(uuid);
		return r;
	}

	void escolherCenas(const QString &uuid)
	{
		auto it = fontes.find(uuid);
		if (it == fontes.end())
			return;
		QMenu menu(this);
		auto *dentro = new QWidget;
		auto *v = new QVBoxLayout(dentro);
		auto *todas = new QCheckBox("Todas as cenas");
		const QSet<QString> marcadas = cenasValidas(*it->second);
		todas->setChecked(marcadas.isEmpty());
		v->addWidget(todas);
		std::vector<std::pair<QString, QCheckBox *>> caixas;
		for (auto &[id, nome] : cenas) {
			auto *c = new QCheckBox(QString(nome).replace("&", "&&"));
			c->setChecked(marcadas.contains(id));
			v->addWidget(c);
			caixas.emplace_back(id, c);
		}
		// Procura a fonte de novo a cada clique: ela pode sumir com o menu aberto.
		auto guardar = [&] {
			QSet<QString> novas;
			for (auto &[id, c] : caixas)
				if (c->isChecked())
					novas.insert(id);
			const QSignalBlocker b(todas);
			todas->setChecked(novas.isEmpty());
			if (auto f = fontes.find(uuid); f != fontes.end()) {
				f->second->cfg.cenas = novas;
				obs_frontend_save();
			}
		};
		for (auto &[_, c] : caixas)
			connect(c, &QCheckBox::toggled, &menu, guardar);
		connect(todas, &QCheckBox::toggled, &menu, [&] {
			for (auto &[_, c] : caixas) {
				const QSignalBlocker b(c);
				c->setChecked(false);
			}
			guardar();
		});
		auto *rolagem = new QScrollArea;
		rolagem->setWidget(dentro);
		rolagem->setWidgetResizable(true);
		rolagem->setFrameShape(QFrame::NoFrame);
		rolagem->setMinimumSize(std::max(200, dentro->sizeHint().width() + 24), std::min(320, dentro->sizeHint().height() + 4));
		auto *acao = new QWidgetAction(&menu);
		acao->setDefaultWidget(rolagem);
		menu.addAction(acao);
		menu.exec(QCursor::pos());
	}

	void lerCenas()
	{
		cenas.clear();
		obs_frontend_source_list l = {};
		obs_frontend_get_scenes(&l);
		for (size_t i = 0; i < l.sources.num; i++)
			cenas.emplace_back(QString::fromUtf8(obs_source_get_uuid(l.sources.array[i])),
					   QString::fromUtf8(obs_source_get_name(l.sources.array[i])));
		obs_frontend_source_list_free(&l);
		// No modo estúdio, esta é a cena que está no ar.
		obs_source_t *s = obs_frontend_get_current_scene();
		cenaAtual = s ? QString::fromUtf8(obs_source_get_uuid(s)) : QString();
		obs_source_release(s);
	}

	void sincronizar()
	{
		for (auto &[_, f] : fontes)
			f->existe = false;
		obs_enum_sources(
			[](void *p, obs_source_t *s) {
				if (!(obs_source_get_output_flags(s) & OBS_SOURCE_AUDIO) || obs_source_removed(s))
					return true;
				auto *eu = static_cast<Painel *>(p);
				QString nome = QString::fromUtf8(obs_source_get_name(s));
				Fonte &f = eu->fonte(QString::fromUtf8(obs_source_get_uuid(s)), nome);
				f.nome = nome;
				f.existe = true;
				f.mudo = obs_source_muted(s);
				f.ligar(s);
				bool ativa = obs_source_active(s);
				if (ativa && !f.ativa)
					f.ultimoSom = agoraMs();
				f.ativa = ativa;
				return true;
			},
			this);
		for (auto it = fontes.begin(); it != fontes.end();) {
			Fonte &f = *it->second;
			if (!f.existe)
				f.soltar();
			// Fonte vigiada que sumiu continua na lista, para dar alerta.
			it = (!f.existe && !f.cfg.ligado) ? fontes.erase(it) : std::next(it);
		}
	}

	QString avaliar(Fonte &f, qint64 agora, bool temRegra, bool &alerta)
	{
		alerta = false;
		if (!f.cfg.ligado)
			return "Não vigiada";
		if (!f.valia)
			return "Não vigiada nesta cena";
		if (!f.existe) {
			alerta = true;
			return "Não encontrada no OBS";
		}
		// Sem regra, uma fonte fora da cena é normal. Com regra, ela deveria estar aqui.
		if (!f.ativa && !temRegra)
			return "Fora da cena atual";
		if (f.estouros.size() >= 3) {
			alerta = true;
			return "Áudio estourando";
		}
		qint64 s = (agora - f.ultimoSom) / 1000;
		if (s >= f.cfg.segundos) {
			alerta = true;
			return QString("%1 há %2 s")
				.arg(!f.ativa ? "Não está ativa nesta cena" : f.mudo ? "Mudo no OBS" : f.bruto > limite ? "Volume baixo demais no OBS" : "Sem som")
				.arg(s);
		}
		if (!f.ativa)
			return "Não está ativa nesta cena";
		if (f.mudo)
			return "Mudo no OBS";
		return s >= 2 ? QString("Em silêncio há %1 s").arg(s) : "Com som";
	}

	void mostrar(const QString &cor, const QString &texto)
	{
		QString estilo = "QLabel { padding: 10px; border-radius: 4px; font-weight: bold; font-size: 14px; color: white; background: " + cor + "; }";
		if (estilo != estiloAviso)
			aviso->setStyleSheet(estiloAviso = estilo);
		if (aviso->text() != texto)
			aviso->setText(texto);
	}

	void atualizar()
	{
		if (encerrado)
			return;
		lerCenas();
		sincronizar();
		const qint64 agora = agoraMs();
		const bool pausado = agora < pausaAte;
		const bool vigiando = !pausado && (!soAoVivo || obs_frontend_streaming_active() || obs_frontend_recording_active());
		const bool comecou = vigiando && !vigiandoAntes;
		vigiandoAntes = vigiando;

		QStringList problemas, naFaixa;
		bool algum = false;
		for (auto &[_, p] : fontes) {
			Fonte &f = *p;
			f.nivel = f.pico.ler();
			f.bruto = f.picoBruto.ler();
			const QSet<QString> regra = cenasValidas(f);
			const bool vale = regra.isEmpty() || regra.contains(cenaAtual);
			const bool entrou = vale && !f.valia;
			f.valia = vale;
			if (comecou || entrou || (f.ativa && !f.mudo && f.nivel > limite))
				f.ultimoSom = agora;
			if (f.ativa && !f.mudo && std::max(f.nivel, f.bruto) >= -0.1f)
				f.estouros.push_back(agora);
			while (!f.estouros.empty() && agora - f.estouros.front() > 4000)
				f.estouros.pop_front();

			bool alerta = false;
			QString texto = vigiando ? avaliar(f, agora, !regra.isEmpty(), alerta) : "Alertas inativos";
			algum |= f.cfg.ligado;
			if (alerta) {
				problemas << f.nome + ": " + texto;
				if (!f.oculta)
					naFaixa << problemas.last();
			} else
				f.oculta = false;
			if (alerta != f.emAlerta) {
				f.emAlerta = alerta;
				f.estado->setStyleSheet(alerta ? "color: #ff6b60; font-weight: bold;" : "");
				blog(alerta ? LOG_WARNING : LOG_INFO, "[%s] %s: %s", ID, f.nome.toUtf8().constData(),
				     alerta ? texto.toUtf8().constData() : "alerta encerrado");
			}
			f.marcar->setText(QString(f.nome).replace("&", "&&"));
			f.estado->setText(texto);
			QString rotulo = "Cenas: todas";
			if (regra.size() == 1) {
				for (auto &[id, nome] : cenas)
					if (regra.contains(id))
						rotulo = "Cena: " + QString(nome).replace("&", "&&");
			} else if (!regra.isEmpty())
				rotulo = QString("Cenas: %1 escolhidas").arg(regra.size());
			f.botaoCenas->setText(rotulo);
			f.barra->setValue(f.mudo ? 0 : std::clamp(int(f.nivel) + 60, 0, 60));
		}

		const qint64 falta = (pausaAte - agora + 999) / 1000;
		pausar->setText(pausado ? QString("Retomar alertas (%1:%2)").arg(falta / 60).arg(falta % 60, 2, 10, QChar('0'))
					: QString("Pausar alertas por 5 min"));
		if (pausado)
			mostrar("#4a5064", "Alertas pausados");
		else if (!algum)
			mostrar("#4a5064", "Marque as fontes que quer vigiar");
		else if (!vigiando)
			mostrar("#4a5064", "Aguardando live ou gravação");
		else if (!problemas.isEmpty())
			mostrar(agora / 500 % 2 ? "#c62828" : "#8e1b1b", problemas.join("\n"));
		else
			mostrar("#1c6b42", "Nenhum problema detectado");

		if (bipe && !problemas.isEmpty() && agora - ultimoBipe > 3000) {
			ultimoBipe = agora;
			MessageBeep(MB_ICONHAND);
		}

		// A faixa aparece no monitor em que está a janela do OBS.
		if (usarFaixa && !naFaixa.isEmpty())
			faixa->avisar(naFaixa.join("\n"), agora / 500 % 2 ? "#c62828" : "#8e1b1b", janela->screen());
		else if (faixa->isVisible())
			faixa->hide();
	}

	void limpar()
	{
		fontes.clear();
		vigiandoAntes = false;
	}

	// As escolhas ficam salvas junto com a coleção de cenas.
	static void salvar(obs_data_t *dados, bool salvando, void *p)
	{
		auto *eu = static_cast<Painel *>(p);
		if (salvando) {
			obs_data_t *d = obs_data_create();
			obs_data_set_int(d, "limite", eu->limite);
			obs_data_set_bool(d, "so_ao_vivo", eu->soAoVivo);
			obs_data_set_bool(d, "bipe", eu->bipe);
			obs_data_set_bool(d, "faixa", eu->usarFaixa);
			obs_data_array_t *a = obs_data_array_create();
			for (auto &[uuid, f] : eu->fontes) {
				obs_data_t *i = obs_data_create();
				obs_data_set_string(i, "uuid", uuid.toUtf8().constData());
				obs_data_set_string(i, "nome", f->nome.toUtf8().constData());
				obs_data_set_bool(i, "vigiar", f->cfg.ligado);
				obs_data_set_int(i, "segundos", f->cfg.segundos);
				obs_data_array_t *ac = obs_data_array_create();
				for (const QString &cena : f->cfg.cenas) {
					obs_data_t *c = obs_data_create();
					obs_data_set_string(c, "uuid", cena.toUtf8().constData());
					obs_data_array_push_back(ac, c);
					obs_data_release(c);
				}
				obs_data_set_array(i, "cenas", ac);
				obs_data_array_release(ac);
				obs_data_array_push_back(a, i);
				obs_data_release(i);
			}
			obs_data_set_array(d, "fontes", a);
			obs_data_set_obj(dados, ID, d);
			obs_data_array_release(a);
			obs_data_release(d);
			return;
		}
		eu->limpar();
		obs_data_t *d = obs_data_get_obj(dados, ID);
		if (!d)
			return;
		// Copia tudo antes: mexer nas caixas dispara um novo salvamento.
		obs_data_set_default_bool(d, "faixa", true); // configurações da versão 1.0
		const bool comFaixa = obs_data_get_bool(d, "faixa");
		const int limite = int(obs_data_get_int(d, "limite"));
		const bool vivo = obs_data_get_bool(d, "so_ao_vivo"), bipe = obs_data_get_bool(d, "bipe");
		obs_data_array_t *a = obs_data_get_array(d, "fontes");
		for (size_t n = 0; n < obs_data_array_count(a); n++) {
			obs_data_t *i = obs_data_array_item(a, n);
			QSet<QString> cenas;
			obs_data_array_t *ac = obs_data_get_array(i, "cenas");
			for (size_t k = 0; k < obs_data_array_count(ac); k++) {
				obs_data_t *c = obs_data_array_item(ac, k);
				cenas.insert(QString::fromUtf8(obs_data_get_string(c, "uuid")));
				obs_data_release(c);
			}
			obs_data_array_release(ac);
			eu->fonte(QString::fromUtf8(obs_data_get_string(i, "uuid")), QString::fromUtf8(obs_data_get_string(i, "nome")),
				  {obs_data_get_bool(i, "vigiar"), std::clamp(int(obs_data_get_int(i, "segundos")), 3, 600), cenas});
			obs_data_release(i);
		}
		obs_data_array_release(a);
		obs_data_release(d);
		const QSignalBlocker b1(eu->cxLimite), b2(eu->cxAoVivo), b3(eu->cxBipe), b4(eu->cxFaixa);
		eu->cxFaixa->setChecked(eu->usarFaixa = comFaixa);
		eu->cxLimite->setValue(limite);
		eu->limite = eu->cxLimite->value();
		eu->cxAoVivo->setChecked(eu->soAoVivo = vivo);
		eu->cxBipe->setChecked(eu->bipe = bipe);
	}

	static void evento(enum obs_frontend_event e, void *p)
	{
		auto *eu = static_cast<Painel *>(p);
		if (e == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP)
			eu->limpar();
		else if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING)
			eu->abrirNaPrimeiraVez();
		else if (e == OBS_FRONTEND_EVENT_EXIT)
			eu->encerrar();
	}

	void abrirNaPrimeiraVez()
	{
		config_t *c = obs_frontend_get_user_config();
		if (config_get_bool(c, "AlertaDeAudio", "JaAberto"))
			return;
		config_set_bool(c, "AlertaDeAudio", "JaAberto", true);
		for (QWidget *w = parentWidget(); w; w = w->parentWidget())
			if (auto *dock = qobject_cast<QDockWidget *>(w)) {
				dock->resize(340, 480);
				dock->show();
				return;
			}
	}

	void encerrar()
	{
		if (encerrado)
			return;
		encerrado = true;
		timer.stop();
		limpar();
		faixa.reset();
		obs_frontend_remove_save_callback(salvar, this);
		obs_frontend_remove_event_callback(evento, this);
	}

public:
	explicit Painel(QMainWindow *pai) : QWidget(pai), janela(pai), faixa(std::make_unique<Faixa>())
	{
		auto *fora = new QVBoxLayout(this);
		aviso = new QLabel;
		aviso->setWordWrap(true);
		aviso->setTextFormat(Qt::PlainText);
		pausar = new QPushButton;
		fora->addWidget(aviso);
		fora->addWidget(pausar);

		auto *rolagem = new QScrollArea;
		rolagem->setWidgetResizable(true);
		rolagem->setFrameShape(QFrame::NoFrame);
		auto *dentro = new QWidget;
		auto *v = new QVBoxLayout(dentro);
		lista = new QVBoxLayout;
		v->addLayout(lista);

		auto *abrir = new QPushButton("Configurações");
		abrir->setCheckable(true);
		auto *ajustes = new QWidget;
		ajustes->hide();
		auto *va = new QVBoxLayout(ajustes);
		va->setContentsMargins(0, 0, 0, 0);
		cxLimite = new Numero(-90, -10, limite, " dB");
		auto *hl = new QHBoxLayout;
		hl->addWidget(new QLabel("Silêncio abaixo de"), 1);
		hl->addWidget(cxLimite);
		cxAoVivo = new QCheckBox("Alertar só durante live ou gravação");
		cxFaixa = new QCheckBox("Mostrar faixa por cima de tudo");
		cxFaixa->setChecked(true);
		cxBipe = new QCheckBox("Tocar som de alerta");
		auto *nota = new QLabel("O som sai pelo computador. Se o OBS captura o áudio do desktop, ele pode ir para a live.");
		nota->setWordWrap(true);
		va->addLayout(hl);
		va->addWidget(cxAoVivo);
		va->addWidget(cxFaixa);
		va->addWidget(cxBipe);
		va->addWidget(nota);
		v->addWidget(abrir);
		v->addWidget(ajustes);
		v->addStretch();
		rolagem->setWidget(dentro);
		fora->addWidget(rolagem, 1);

		connect(abrir, &QPushButton::toggled, ajustes, &QWidget::setVisible);
		connect(pausar, &QPushButton::clicked, this, [this] {
			pausaAte = agoraMs() < pausaAte ? 0 : agoraMs() + 300000;
			atualizar();
		});
		connect(cxLimite, &QSpinBox::editingFinished, this, [this] { limite = cxLimite->value(); obs_frontend_save(); });
		connect(cxAoVivo, &QCheckBox::toggled, this, [this](bool on) { soAoVivo = on; obs_frontend_save(); });
		connect(cxBipe, &QCheckBox::toggled, this, [this](bool on) { bipe = on; obs_frontend_save(); });
		connect(cxFaixa, &QCheckBox::toggled, this, [this](bool on) { usarFaixa = on; obs_frontend_save(); });
		connect(faixa->pausar, &QPushButton::clicked, this, [this] {
			pausaAte = agoraMs() + 300000;
			atualizar();
		});
		connect(faixa->ocultar, &QPushButton::clicked, this, [this] {
			for (auto &[_, f] : fontes)
				f->oculta = f->emAlerta;
			atualizar();
		});
		connect(&timer, &QTimer::timeout, this, [this] { atualizar(); });
		obs_frontend_add_save_callback(salvar, this);
		obs_frontend_add_event_callback(evento, this);
		timer.start(200);
	}
	~Painel() override { encerrar(); }
};

} // namespace

bool obs_module_load(void)
{
	auto *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!janela)
		return false;
	auto *painel = new Painel(janela);
	if (!obs_frontend_add_dock_by_id(ID, "Alerta de Áudio", painel)) {
		delete painel;
		return false;
	}
	blog(LOG_INFO, "[%s] versao 1.1.0 carregada", ID);
	return true;
}
