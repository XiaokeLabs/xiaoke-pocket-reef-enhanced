#pragma once
namespace camera_meter {
bool start();
int sample(int& bias);
void stop();
}
