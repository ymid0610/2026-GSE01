# 로컬 월드 모니터링

## 실행

루트의 **PlayMonitoring.cmd**를 더블클릭한다. 게임이 없으면 실행하고 브라우저로
**http://127.0.0.1:8765/** 를 연다. 이미 모니터링 서버가 있으면 해당 세션을 표시한다.
PlayOpenWorld.cmd로 게임을 실행한 뒤 위 주소를 열어도 된다.

실제 사용에는 별도 웹 서버, Node.js, 인터넷 연결이 필요하지 않다.
HTML 파일을 직접 여는 대신 HTTP 주소로 접속해야 JSON을 받을 수 있다.
실행 중인 이전 버전 게임은 종료 후 새 실행파일로 다시 실행해야 한다.

    x64\Release\SimpleGame.exe --monitor-port 8877

포트를 바꾸면 http://127.0.0.1:8877/ 에 접속한다. 허용 범위: 1024~65535.
비활성화 옵션: --no-monitor. 포트 충돌/HTML 누락 시 게임은 계속 실행하고 콘솔에 오류를 남긴다.

    msbuild SimpleGame.sln /p:Configuration=Release /p:Platform=x64 /m

빌드 시 SimpleGame/Monitoring/index.html을 실행파일 옆 Monitoring 폴더로 복사한다.

## 표시 정보

| 영역 | 내용 |
|---|---|
| NPC | 직업·목표·행동·위치·거점·목적지, HP/최대 HP·산소·허기, 자산·식량·화물, weight·깨달음, 공격자·범죄/구조 타이머, 처치·발견·인지 소문 |
| 마을 | 소속/생존 주민·체류자, 금고·주민 자산, 식량·화물·전력·산소, 매입/판매 가격, 평균 생존 수치, 위험 주민·체류 범죄자·최근 폭력 |
| 개체 수 | NPC/몹 각각 전체·생존·구조/재생 대기. 플레이어는 NPC 수에서 제외 |
| 사건 | 살인·전투 사망·사냥·거래·구조/재생·생존 고갈·훈련·깨달음·소문 생성/전달 |
| 추가 지표 | 지도, 최근 3분 개체 추이, 생존/치안/보급 경고, 전체 화폐량 보존, 수신 누락·연결/원본 갱신 지연 |

개체 목록에서 종류·마을·상태·이름/행동/ID 필터와 체력·자산·weight 정렬을 지원한다.
지도 점이나 행을 선택하면 개체 상세와 알려진 소문을 표시한다.
JSON 저장 버튼으로 현재 스냅샷을 다운로드한다. 대시보드는 읽기 전용이다.

게임 P는 실제 월드 정지, 대시보드의 수신 정지는 HTML에만 적용된다.
F8로 채석장에 전환하면 runtime.active=false를 표시한다.
최소화 여부, 배속, 일시정지 상태도 메시지에 포함한다.

## 살인과 소문

기존 게임의 처치 후 12초 구조 규칙은 유지한다.
범죄 상태(crime>0)의 사람이 사람을 처치하면 murder / 살인,
그 외 사람의 전투 사망은 kill, 야수 사냥은 hunt, 가해자 없는 고갈은 survival_death다.
범죄 타이머를 이용한 분류이며 전투 전 과정의 법적 정당방위 판정은 아니다.
같은 사망에 사건/카운터/보상이 중복 생성되지 않는다.

사람의 전투 사망 발생 시 반경 12의 살아 있는 인간을 목격자로 기록한다. 가해자는 제외한다.
목격자가 없으면 소문을 생성하지 않는다. 플레이어도 목격/인지 대상이다.
3초마다 같은 마을 안 거리 4 미만의 주민끼리 소문당 최대 한 명에게 전달한다.
이미 아는 상대와 가해자에게는 전파하지 않으며 개체별 인지를 중복 없이 보관한다.
소문 생성/전달 사건은 원본 전투 사건 ID를 연결하여 출처를 추적한다.
허위 소문·평판·AI 의사결정에 대한 영향은 이번 범위에 포함하지 않는다.

## HTTP JSON 규격

- GET / : HTML 대시보드.
- GET /api/state : UTF-8 JSON 스냅샷.
- GET /api/health : 서버 생존 확인.
- 로컬 루프백 127.0.0.1에만 바인딩. 수정 API 없음.
- GET 이외 메서드 405, 미지원 경로 404. CORS 공개 없음.
- Content-Type: application/json; charset=utf-8. Cache-Control: no-store.
- 게임은 실제 시간 약 500ms마다 메시지를 게시한다.
- HTML은 응답 수신 후 500ms 뒤 다음 요청을 보내 요청이 겹치지 않는다.
- 게임 스레드에서 직렬화 후 mutex로 문자열만 전달한다.
- HTTP 스레드는 월드 데이터에 직접 접근하지 않으며 느린 클라이언트가 게임 갱신을 막지 않는다.
- 연결 실패 시 마지막 정상 상태를 유지하고 재시도한다.
- 응답이 정상이어도 publishedAtMs가 3초 이상 오래되면 원본 갱신 지연을 표시한다.

메시지 예시 (배열 내용 축약):

~~~json
{
  "schemaVersion": 1,
  "type": "world_snapshot",
  "sessionId": "process-id-start-time",
  "sequence": 25,
  "publishedAtMs": 1791850000000,
  "worldTime": 12.5,
  "runtime": {"active":true,"paused":false,"visible":true,"speed":1,"intervalMs":500},
  "summary": {
    "npcTotal":210,"npcAlive":210,"mobTotal":126,"mobAlive":120,
    "critical":1,"criminals":0,"moneyTotal":58060,"moneyDrift":0,"daylight":true
  },
  "counters": {
    "trades":0,"hunts":0,"raids":0,"studies":0,
    "deaths":0,"murders":0,"rumorSpreads":0
  },
  "agents": [], "towns": [], "ruins": [],
  "eventWindow": {"firstId":1,"lastId":1,"capacity":512},
  "events": [], "rumors": []
}
~~~

사건 예시:

~~~json
{
  "id":32,"time":18.5,"type":"murder",
  "actor":4,"target":2,"town":-1,
  "x":12.3,"y":-5.6,"amount":30,"source":0,
  "message":"약탈자 4 → 사냥꾼 2 살인 / 30 C 이전"
}
~~~

id: 세션 내 증가 ID. actor/target/town의 -1: 해당 개체/마을 없음 또는 야외.
amount: 거래/훈련/살인에서는 금액 C, hunt에서는 자원 수, rumor_created에서는 목격자 수.
source: 소문 관련 사건에서 원본 전투 사건 ID, 일반 사건은 0.
rumors.id/sourceEvent: 원본 사건 ID, holders: 인지 개체 ID 배열.

towns.residents: 플레이어/몹을 제외한 소속 주민 수.
present: 살아 있는 체류 인간 수이며 방문자/플레이어 포함.
averageHpPercent: 살아 있는 소속 주민의 최대 HP 대비 비율 평균.
summary.critical/criminals: 살아 있는 인간 기준, 플레이어 포함.
recentViolence: 최근 게임 시간 60초 내 해당 마을에서의 살인/전투 사망.
moneyTotal: 플레이어·주민·마을 금고 합. moneyDrift: 최초 생성 대비 차이.

## 보관과 제한

서버는 최근 사건 512건, 소문 128건을 보관한다. 만료 소문은 개체 인지 목록에서도 제거한다.
HTML은 수신 사건 최대 2,000건을 중복 없이 보관하며 필터 결과 중 최근 200건을 표시한다.
소문 패널에는 최근 60건을 표시한다.
원본 사건이 사건 버퍼에서 만료돼도 남은 소문의 요약/원본 ID는 유지한다.
장시간 미접속으로 서버 보관 범위를 넘은 사건은 누락 경고로 표시한다.
sessionId가 바뀌면 이전 세션의 사건·추이·선택을 초기화한다.
디스크 영구 로그·원격 PC 접속·다중 프로세스 통합·WebSocket은 포함하지 않는다.
현재 전송은 HTTP JSON 폴링이며 기존 채석장 내부 개체 상세는 포함하지 않는다.

## 검증

    Tools\TestMonitoring.cmd

Visual Studio 2022와 Node.js 필요. 독립 Tests/SimulationTests.vcxproj로 컴파일한다.
살인·목격·전파·중복 방지·JSON 유니코드·실제 HTTP·포트 충돌·종료를 확인한다.

기존 월드 테스트:

    msbuild Tests\SimulationTests.vcxproj /p:Configuration=Release /p:Platform=x64 /p:TestName=OpenWorldTests
    x64\Tests\OpenWorldTests.exe

게임 실행 중 실제 Chrome UI 테스트:

    node Tests\monitoring-browser.mjs

기본 경로의 Chrome과 Node.js 필요. 별도 헤드리스 프로필을 x64/Tests에 둔다.
개체 수·필터·검색·선택·수신 정지/재개·사건 필터·재연결·모바일 폭을 확인한다.
화면 결과: Reports/MONITORING_PREVIEW.png.

주요 구현: MonitoringSnapshot (JSON), MonitoringServer (HTTP), Monitoring/index.html,
OpenWorldModel (사건/소문), SimpleGame.cpp (게시·서버 수명).

## 7개 마을 확장 JSON

현재 NPC 210명, 마을 7곳, 주택 252채, 야수 126마리를 표시한다.
agents: house, migrationTarget, migrationNews, migrationReason, caution, ambition, curiosity, knownNews 추가.
houses: id, town, occupant, reservedFor, x, y. occupant/reservedFor의 -1은 없음.
news: id, origin, created, safety, prosperity, discovery, message. 우편으로 전달되는 실제 소식 스냅샷.
mail: id, news, from, to, carrier, sent, eta, channel, delivered, expired. 우편망의 eta는 도착 시간, 전령의 eta는 예상 시간.
world: extent, townRadius, walkSpeed, neighborDistance. 마을 간 지도 축척에 사용한다.
counters: mailDelivered, courierDelivered, migrations 추가. towns: capacity, danger, receivedNewsCount, radius 추가.
사건: news_published, mail_sent, mail_delivered, mail_expired, courier_departed, courier_delivered, migration_started, migration_arrived, migration_cancelled.
소통·이주 사건의 source는 news ID이며 전투 소문 사건의 source는 기존 원본 전투 사건 ID다. 둘은 별도 ID 공간이다.
새 필드는 schemaVersion 1의 하위 호환 확장이며 기존 agents/towns/events 필드는 유지한다.
메일은 최대 약 256건, 소식은 256건을 보관하며 개체/마을의 수신 기억은 각각 최근 32건이다.
