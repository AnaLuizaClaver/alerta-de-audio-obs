<div align="center">

# 🎙️ Alerta de Áudio para OBS

**Descubra que o microfone falhou antes que o chat da live avise.**

![Versão](https://img.shields.io/badge/vers%C3%A3o-1.1.0-2f6fed)
![OBS](https://img.shields.io/badge/OBS-33%2B-302E31?logo=obsstudio&logoColor=white)
![Windows](https://img.shields.io/badge/Windows-64%20bits-0078D4)
![Licença](https://img.shields.io/badge/licen%C3%A7a-GPL--2.0--or--later-1c6b42)

### [⬇️ Baixar o instalador](../../releases/latest)

![Faixa de alerta](docs/faixa.png)

</div>

## O que é

Um plugin para o OBS Studio que vigia o áudio da transmissão e avisa quem está operando quando algo dá errado. Ele nasceu no ministério de multimídia de uma igreja, mas serve para qualquer live.

Tudo em português, dentro do próprio OBS.

## O que ele avisa

| Alerta | Quando aparece |
|---|---|
| 🔇 **Sem som** | O microfone parou de mandar áudio (cabo solto, bateria, mesa desligada) |
| 🤫 **Mudo no OBS** | Alguém deixou a fonte no mudo |
| 🔉 **Volume baixo demais** | O som chega, mas o volume no OBS está quase zerado |
| 📢 **Áudio estourando** | O som está alto demais e distorcendo |
| 👻 **Não encontrada** | A fonte foi apagada do OBS |
| 🎬 **Não está ativa nesta cena** | Você escolheu a cena para a fonte, mas ela não está lá |

## Recursos

- **Faixa por cima de tudo:** aparece mesmo com o OBS minimizado e fica fora das capturas de tela.
- **Regras por cena:** vigie o microfone do pastor só na Pregação e a mesa de som só no Louvor.
- **Tempo ajustável:** cada fonte tem o próprio tempo de espera antes do aviso.
- **Pausa de 5 minutos:** para a oração e outros momentos de silêncio.
- **Só ao vivo:** se quiser, alerta apenas durante a live ou gravação.
- **Som de alerta** opcional.

## Como instalar

> **Precisa de:** Windows 64 bits e **OBS 33 ou mais novo**. Confira em **Ajuda > Sobre**.

1. Baixe o `Instalar-Alerta-de-Audio.exe` na [página de versões](../../releases/latest).
2. **Feche o OBS.**
3. Abra o instalador e confirme.
4. Abra o OBS. O painel aparece sozinho na primeira vez. Depois, ele fica em **Painéis > Alerta de Áudio**.

<details>
<summary><b>O Windows mostrou "editor desconhecido"?</b></summary>

<br>

O instalador não tem assinatura digital paga, por isso o aviso pode aparecer. Baixe somente pela página de versões deste repositório. Se preferir, confira o código e [compile você mesmo](#para-quem-programa).

</details>

## Como configurar

<img src="docs/painel.png" alt="Painel do Alerta de Áudio" align="right" width="320">

**1. Marque as fontes** que quer vigiar, como o microfone e a mesa de som.

**2. Ajuste o "Avisar após".** É quanto tempo a fonte pode ficar sem som antes do alerta.

**3. Escolha as cenas.** Clique em **Cenas: todas** e marque onde a fonte deve ser vigiada.

<img src="docs/cenas.png" alt="Menu de escolha das cenas" width="206">

**4. Abra as Configurações** para definir o limite de silêncio, a faixa, o som e se o alerta vale só durante a live.

<br clear="right">

### Sugestão para começar

| Fonte | Cenas | Avisar após |
|---|---|---|
| Microfone do pastor | Pregação | 20 a 30 s |
| Mesa de som | Louvor | 10 a 15 s |

Está avisando à toa? Aumente o tempo. Está demorando? Diminua.

### Durante a live

- **Pausar 5 min** silencia todos os alertas por 5 minutos.
- **Ocultar** esconde os problemas atuais da faixa. Ela volta se surgir outro.

## Cuidados

- **Telão:** use **Estender** no Windows, não **Duplicar**. Com a tela duplicada, a faixa pode aparecer para o público.
- **Som de alerta:** ele sai pelo computador. Se o OBS captura o áudio do desktop, o som pode ir para a live.
- **Outro computador:** as escolhas ficam salvas na coleção de cenas do OBS, então é preciso configurar em cada máquina.
- **Antes de um evento:** faça uma gravação curta e confira se a faixa não aparece no vídeo.

## Como remover

Feche o OBS, abra o instalador de novo e escolha **Não**.

## Para quem programa

Feito em C++ com a API do OBS e Qt 6. O código está em [`src`](src).

<details>
<summary><b>Como compilar</b></summary>

<br>

Você precisa de:

- Visual Studio Build Tools com C++. O caminho está no `compilar.bat`: ajuste se o seu for diferente.
- OBS 33.0.3 instalado
- [Código do OBS 33.0.3](https://github.com/obsproject/obs-studio/releases/tag/33.0.3) (`OBS-Studio-33.0.3-Sources.tar.gz`), extraído
- [Qt 6 do obs-deps](https://github.com/obsproject/obs-deps/releases/tag/2026-10-23) (`windows-deps-qt6-2026-10-23-x64.zip`), extraído

```bat
src\compilar.bat C:\obs-src C:\qt6 "C:\Program Files\obs-studio" C:\saida
```

O plugin e o instalador ficam na pasta de saída. Use caminhos sem acentos e sem espaços para o código, o Qt e a saída.

</details>

## Encontrou um problema?

Abra uma [issue](../../issues) contando o que aconteceu, a versão do OBS e, se puder, um print do painel.

## Licença

[GPL 2.0 ou posterior](LICENSE), compatível com a licença do OBS Studio. Projeto independente, sem vínculo com o OBS Project.
