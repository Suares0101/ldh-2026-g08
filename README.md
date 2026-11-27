# Sistema Musical com 3 Buzzers

Firmware em C para o ATmega328P (16 MHz), com três modos: reprodução de
presets da EEPROM, reprodução de notas enviadas por UART e gravação de novos
presets a partir de ficheiros MIDI. São armazenáveis dois presets de até 255
eventos; os botões B1 e B2 selecionam os presets 1 e 2. Os três buzzers podem
tocar em simultâneo, uma voz por buzzer.

| | |
| --- | --- |
| Unidade curricular | Laboratórios de Desenvolvimento de Hardware (LDH) |
| Curso | CTeSP em Sistemas Eletrónicos e Computadores — IPCA/UPCA |
| Ano letivo | 2026/2027 |
| Grupo | 8 — Luís Miranda e Rodrigo |
| Docentes | Carlos Ferreira e Carlos Silva |

## Índice

- [Objetivo](#objetivo)
- [Guia rápido](#guia-rápido)
- [Modos de funcionamento](#modos-de-funcionamento)
- [Hardware](#hardware)
- [Comunicação UART](#comunicação-uart)
- [Formato da trama de gravação](#formato-da-trama-de-gravação)
- [Implementação](#implementação)
- [Fluxograma](#fluxograma)
- [Testes](#testes)
- [Limites atuais](#limites-atuais)
- [Decisões em aberto](#decisões-em-aberto)
- [Estrutura do repositório](#estrutura-do-repositório)
- [Compilar e carregar](#compilar-e-carregar)
- [Entregas](#entregas)

## Objetivo

Sistema embebido que reproduz música em 3 buzzers (uma voz por buzzer),
alimentado por USB e controlado por botões e por um terminal série no PC.

## Guia rápido

1. Ligar a placa ao PC por USB. Arranca no modo 1 (LED1 aceso) e envia
   `Modo 1` pela UART.
2. Carregar em B3 para mudar de modo (1 → 2 → 3 → 1). O LED aceso indica o
   modo.
3. **Modo 1:** carregar em B1 ou B2 para tocar o preset 1 ou 2.
4. **Modo 2:** abrir um terminal série a 9600 baud e enviar, por exemplo,
   `B1_440_500` (buzzer 1, 440 Hz, 500 ms).
5. **Modo 3:** abrir `src/midi_para_trama.pyw`, escolher o ficheiro `.mid`, o
   slot (1 ou 2) e a porta COM, e enviar. Depois do reinício da placa,
   carregar em B3 até acender o LED3 e confirmar na aplicação.

## Modos de funcionamento

O botão B3 percorre os modos pela ordem 1 → 2 → 3 → 1. Um LED indica o modo
ativo (LED1 = modo 1, LED2 = modo 2, LED3 = modo 3). Mudar de modo interrompe
a reprodução em curso e descarta comandos ou tramas incompletos. B1 e B2 só
atuam no modo 1.

| Modo | Descrição |
| --- | --- |
| 1 – Presets | B1 toca o preset 1 e B2 toca o preset 2, guardados na EEPROM. Os três buzzers reproduzem as frequências dos eventos. Carregar noutro botão de preset recomeça com a música escolhida. |
| 2 – Live | O PC envia um ou mais comandos `B<buzzer>_<Hz>_<ms>` por UART. Cada comando toca no buzzer indicado sem guardar a nota; duração `0` pára esse buzzer. |
| 3 – Gravação | O PC envia a trama binária gerada pelo conversor MIDI. A placa valida os eventos e o checksum e grava o slot 1 ou 2 na EEPROM. |

## Hardware

Pinos usados no protótipo de teste (Arduino Uno, com a mesma ligação usada no
Tinkercad):

| Função | Pino Uno | Pino AVR |
| --- | --- | --- |
| Buzzer 1 | D8 | PB0 |
| Buzzer 2 | D9 | PB1 |
| Buzzer 3 | D10 | PB2 |
| Botão B1 (preset 1 no modo 1) | D2 | PD2 |
| Botão B2 (preset 2 no modo 1) | D3 | PD3 |
| Botão B3 (muda de modo) | D4 | PD4 |
| LED1 (modo 1) | D5 | PD5 |
| LED2 (modo 2) | D6 | PD6 |
| LED3 (modo 3) | D7 | PD7 |
| UART RX/TX | D0/D1 | PD0/PD1 |

- Microcontrolador: ATmega328P a 16 MHz.
- Alimentação: USB (5 V).
- Botões ligados a GND quando premidos; as entradas usam as resistências
  pull-up internas.
- Os três buzzers são passivos (sem oscilador interno). O firmware gera a
  onda quadrada de cada um, por isso cada buzzer pode tocar uma frequência
  diferente.
- No protótipo de teste foram usados transdutores LOUDITY LD-BZEN-1201
  (ressonância nominal ≈ 2,4 kHz). Para a placa final está previsto o
  CEM-1206S.
- Na placa final, cada buzzer é ligado através de um driver, para não exceder
  o limite de corrente dos GPIO.
- Os três LEDs indicam exclusivamente o modo ativo.
- Na montagem é obrigatório ligar a massa (GND) comum entre a placa e os
  buzzers; sem ela, os buzzers tocam de forma errada.
- Placa final: PCB própria de 2 camadas, desenhada em Altium, com ponte
  USB-UART e conector ISP (ficheiros a adicionar na entrega E3).
- Simulação do circuito em Tinkercad, usada para preparar a montagem.

## Comunicação UART

Configuração: **9600 baud, 8 bits de dados, sem paridade, 1 stop bit (8-N-1)**.
O terminal série deve usar 9600 baud. Ao mudar de modo, a placa envia
`Modo <n>`.

### Modo live

Formato do comando:

```text
B<buzzer>_<frequência em Hz>_<duração em ms>
```

Exemplo com dois buzzers ao mesmo tempo:

```text
B1_440_500 B2_660_500
```

- Buzzer: `1` a `3`; frequência aceite: 100 Hz a 2400 Hz; duração: 50 ms a
  2000 ms.
- Frequências muito abaixo da ressonância dos buzzers (por exemplo 100 Hz a
  200 Hz) podem soar fracas ou ásperas.
- Separar comandos com espaços, tabulações ou Enter (LF/CRLF). Cada comando é
  processado assim que chega o separador, sem esperar pelo fim da linha.
- Uma duração de `0` pára o buzzer indicado e ignora a frequência. Exemplo:
  `B2_100_0`.
- Respostas: `OK` para um comando válido, `OK: pausa` para uma pausa e
  `ERRO: comando invalido` para um comando inválido.
- O buffer aceita comandos até 31 caracteres; comandos maiores são rejeitados.

## Formato da trama de gravação

No modo 3, enviar os bytes binários produzidos por `src/midi_para_trama.pyw`.
Os campos são transmitidos por ordem, um byte de cada vez:

| Campo | Tamanho | Descrição |
| --- | --- | --- |
| Cabeçalho | 1 byte | `0xAA` |
| Slot | 1 byte | Música a substituir: `1` ou `2` |
| Comprimento | 2 bytes | Número de bytes dos eventos, big-endian: 3 a 765, múltiplo de 3 |
| Eventos | 3 bytes cada | Buzzer/canal (1–3), nota MIDI (0 ou 60–95), duração em unidades de 10 ms (5–200) |
| Checksum | 1 byte | XOR de todos os bytes anteriores |

- Cada preset aceita de 1 a 255 eventos. A nota MIDI `0` é uma pausa no buzzer
  desse evento; as outras notas aceites são 60–95 (C4–B6, ≈ 262–1976 Hz).
- A aplicação permite escolher os slots 1 e 2, que correspondem aos botões B1 e
  B2 no modo 1.
- A EEPROM só é atualizada depois de validar slot, comprimento, eventos e
  checksum. O slot fica inválido durante a escrita e só é marcado válido no
  fim.
- Se a trama parar a meio durante mais de 2 s, a placa responde
  `ERRO: timeout da trama MIDI` e volta a esperar um novo cabeçalho.
- Respostas: `OK: musica <slot> gravada (<eventos> eventos)` em caso de
  sucesso; `ERRO: comprimento de trama invalido` ou
  `ERRO: trama MIDI invalida` em caso de erro.
- No modo 1, tocar um slot vazio ou inválido responde
  `ERRO: musica vazia ou invalida`.
- A alteração do formato interno da EEPROM invalida os presets gravados por
  firmware anterior; depois de atualizar o firmware, voltar a gravar cada
  música que se pretende manter.
- O conversor necessita de `mido` e `pyserial` (`pip install mido pyserial`).
  Para abrir a aplicação gráfica sem uma janela CMD, executar
  `src\midi_para_trama.pyw` (duplo clique no Windows).
- Ao abrir a porta série, o Uno reinicia e volta ao modo 1; carregar em B3 até
  selecionar o modo 3 quando a aplicação pedir. Fechar o Monitor Série antes
  de enviar.

## Implementação

- Firmware em C: `main`, `buttons`, `buzzer`, `presets`, `serial_modes` e
  `uart`. O programa começa em `main()` (inicialização e ciclo infinito sem
  bloqueios).
- `include/` – cabeçalhos com a configuração (`config.h`) e as interfaces dos
  módulos.
- GPIO, Timer2, UART e EEPROM são controlados diretamente pelos registos AVR
  e pela avr-libc. Não é usada nenhuma função da biblioteca Arduino
  (`Serial`, `EEPROM`, `millis`, `digitalWrite`, etc.).
- Timer2 usa CTC, prescaler 8 e comparação a cada 20 μs para atualizar os
  sinais dos três buzzers e fornecer a base de tempo do firmware.
- `src/midi_para_trama.pyw` – conversor de ficheiros MIDI para a trama binária
  recebida no modo 3. Usa 9600 baud fixos (igual ao firmware) e mostra a trama
  em hexadecimal antes de a enviar.

## Fluxograma

```mermaid
flowchart TD
    A([Início]) --> B[Inicializar sistema]
    B --> C[Configurar UART, EEPROM, botões, LEDs e buzzers]
    C --> D[Selecionar modo 1]
    D --> E[Executar ciclo principal]

    E --> F{Botão B3 premido?}
    F -- SIM --> G[Avançar para o modo seguinte]
    G --> H[Parar reprodução e atualizar LEDs]
    H --> E

    F -- NÃO --> I{Qual o modo ativo?}

    I -- Modo 1 --> J{Botão B1 ou B2 premido?}
    J -- B1 --> K[Ler preset 1 da EEPROM]
    J -- B2 --> L[Ler preset 2 da EEPROM]
    J -- Nenhum --> E
    K --> M[Reproduzir música nos 3 buzzers]
    L --> M
    M --> E

    I -- Modo 2 --> N[Receber comando UART]
    N --> O{Comando válido?}
    O -- SIM --> P[Ativar ou parar buzzer indicado]
    O -- NÃO --> Q[Enviar mensagem de erro]
    P --> E
    Q --> E

    I -- Modo 3 --> R[Receber trama MIDI por UART]
    R --> S{Trama válida?}
    S -- SIM --> T[Gravar preset na EEPROM]
    S -- NÃO --> U[Enviar mensagem de erro]
    T --> E
    U --> E
```

## Testes

Casos de teste a ensaiar no protótipo e, depois, na placa final. A coluna
"Resultado" é preenchida durante os ensaios.

| ID | Teste | Resultado esperado | Resultado |
| --- | --- | --- | --- |
| T01 | Ligar a placa por USB | LED1 aceso; UART envia `Modo 1` | |
| T02 | Carregar em B3 três vezes | Modos 2, 3 e 1; um só LED aceso de cada vez | |
| T03 | Modo 1: B1 e B2 com presets gravados | Toca o preset 1 / preset 2 nos 3 buzzers | |
| T04 | Modo 1: slot vazio | `ERRO: musica vazia ou invalida` | |
| T05 | Modo 1: desligar e voltar a ligar | Os presets mantêm-se (EEPROM) | |
| T06 | Modo 2: `B1_440_500` | `OK` e 440 Hz durante 500 ms no buzzer 1 | |
| T07 | Modo 2: `B1_440_500 B2_660_500 B3_880_500` | Os 3 buzzers tocam ao mesmo tempo | |
| T08 | Modo 2: `B2_100_0` | `OK: pausa` e o buzzer 2 pára | |
| T09 | Modo 2: `B4_440_500` ou `B1_50_500` | `ERRO: comando invalido` | |
| T10 | Modo 3: trama válida para o slot 1 | `OK: musica 1 gravada (...)`; B1 toca a nova música | |
| T11 | Modo 3: trama com checksum errado | `ERRO: trama MIDI invalida`; EEPROM não muda | |
| T12 | Modo 3: trama interrompida a meio | `ERRO: timeout da trama MIDI` após 2 s | |
| T13 | Mudar de modo durante a reprodução | A reprodução pára e o novo LED acende | |

## Limites atuais

- 2 músicas guardadas na EEPROM (presets 1 e 2); cada slot ocupa 512 bytes:
  2 bytes de metadados e até 510 bytes de eventos compactados, totalizando
  os 1024 bytes da EEPROM do ATmega328P.
- Máximo de 255 eventos por música. A trama UART transporta os eventos em
  3 bytes cada; o firmware compacta-os para 2 bytes por evento na EEPROM.
- Gama de frequências no modo live: 100 Hz a 2400 Hz. Nos presets, as notas
  MIDI 60–95 correspondem a ≈ 262–1976 Hz.
- O volume e o timbre dependem da frequência e do buzzer; devem ser
  confirmados com os buzzers e drivers finais.
- O Timer2 é usado pelo firmware para os três buzzers e para a base de tempo,
  e não está disponível para outras funções.
- A EEPROM tem um número limitado de ciclos de escrita; evitar regravações
  desnecessárias.

## Decisões em aberto

- Forma de parar uma música no modo 1 sem mudar de modo (atualmente pára ao
  mudar de modo com B3).
- Mudança automática para o modo 3 ao receber o cabeçalho `0xAA` nos modos 1
  e 2 (evita carregar em B3 depois do reinício da placa) — em teste.
- Respostas da UART: manter `OK`/`ERRO` com texto ou passar a ACK/NACK.
- Gama de frequências do modo live: manter 100–2400 Hz ou alinhar com a gama
  das notas MIDI (≈ 262–1976 Hz).

## Estrutura do repositório

```text
.
├── docs/            # requisitos, estado da arte, casos de uso e PDFs das entregas
├── include/         # configuração e interfaces C
├── src/             # firmware C e conversor MIDI em Python
├── platformio.ini
└── README.md
```

## Compilar e carregar

Toolchain: PlatformIO com avr-gcc (placa `uno`), ATmega328P a 16 MHz. Na raiz
do projeto:

```powershell
pio run -e uno
pio run -e uno --target upload
```

O comando de upload usa a porta predefinida pelo PlatformIO. Para selecionar
uma porta específica, acrescentar `--upload-port COM3` (substituir pela porta
ligada à placa).

## Entregas

Todas as entregas são feitas neste repositório, com a tag da entrega, até às
23h59 da data indicada.

| Entrega | Data | Tag | Ficheiro | Estado |
| --- | --- | --- | --- | --- |
| E1 – Problem statement e planeamento | 02/11/2026 | `E1` | `docs/E1_Grupo08.pdf` | Entregue |
| E2 – Análise e design (apresentação) | 19/11/2026 | `E2` | `docs/E2_g8.pdf` | Entregue |
| E3 – Esquemático, PCB e ficheiros de fabrico | 14/12/2026 | `E3` | `hardware/`, `production/` | Por fazer |
| T1 – Teste escrito (individual) | 08/01/2027, 09:00 | — | — | — |
| PF – Projeto final e demonstração | 29/01/2027 | `PF` | `firmware/`, `docs/`, `presentation/` | Por fazer |
