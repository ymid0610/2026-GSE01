#pragma once

// 월드 바닥의 X/Y 위치다. 모델 높이는 별도 값이며, 넓은 맵의 좌표 정밀도를 위해 double을 쓴다.
struct WorldPosition
{
    double x = 0, y = 0;
};
