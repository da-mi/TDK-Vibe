#pragma once
#include <Arduino.h>

// Live line plots and bar plots — all landscape orientation (320x172).

void plot_show_accel();   // accelerometer line plot
void plot_show_gyro();    // gyroscope line plot
void plot_show_bars();    // accelerometer level (bar chart)

void plot_push_accel(float ax, float ay, float az);
void plot_push_gyro (float gx, float gy, float gz);
void plot_update_bars(float ax, float ay, float az);
