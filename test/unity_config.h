/* test/unity_config.h
 *
 * Tells Unity how to print on the NUCLEO-G474RE: every character goes out
 * LPUART1 (PA2), which the on-board ST-LINK forwards to the PC as a virtual
 * COM port. PlatformIO reads that port to collect the test results.
 */
#ifndef UNITY_CONFIG_H
#define UNITY_CONFIG_H

void unity_output_start(void);
void unity_output_char(int c);
void unity_output_flush(void);
void unity_output_complete(void);

#define UNITY_OUTPUT_START()    unity_output_start()
#define UNITY_OUTPUT_CHAR(c)    unity_output_char(c)
#define UNITY_OUTPUT_FLUSH()    unity_output_flush()
#define UNITY_OUTPUT_COMPLETE() unity_output_complete()

#endif /* UNITY_CONFIG_H */