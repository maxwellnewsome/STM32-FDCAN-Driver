import pytest
import can 
import serial

CAN_PORT = "COM5";
UART_PORT = "COM3"
UART_BAUD = 115200

@pytest.fixture(scope="session")
def bus():
    b = can.Bus(interface="slcan", channel=CAN_PORT, bitrate=500000, data_bitrate=2000000) #runs before the first test
    yield #hands b to tests
    b.shutdown() #called after all tests finish. This is the teardown

@pytest.fixture(scope="session")
def uart():
    u = serial.Serial(UART_PORT, UART_BAUD, timeout=1)
    yield u 
    u.close()

#read all leftover frames in buffer and throw them away before each test

@pytest.fixture(autouse=True)
def clean_bus(bus): 
    while bus.recv(timeout=0.05) is not None:
        pass # do nothing

