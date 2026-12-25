from tkinter import *
import serial
import glob
import binascii
from matplotlib.figure import Figure 
import matplotlib.pyplot as plt
from matplotlib.backends.backend_tkagg import (FigureCanvasTkAgg,NavigationToolbar2Tk) 
from collections import deque
import numpy as np
import csv
import array

ports = glob.glob('/dev/tty[A-Za-z]*')
root = Tk()

ser = serial.Serial()


chosenport = StringVar(root)
chosenport.set(ports[0])

status_array = bytearray([ord('$'),ord('R'),ord('U'),ord('S'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_CPS_array = bytearray([ord('$'),ord('R'),ord('C'),ord('S'),0,ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_leveled_CPS_array = bytearray([ord('$'),ord('R'),ord('C'),ord('S'),1,ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_temperature_array = bytearray([ord('$'),ord('R'),ord('D'),ord('T'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_set_bias_volt_array = bytearray([ord('$'),ord('R'),ord('B'),ord('V'),0,ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_meas_bias_volt_array = bytearray([ord('$'),ord('R'),ord('B'),ord('V'),1,ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_histogram_array = bytearray([ord('$'),ord('R'),ord('H'),ord('G'),0,ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_histogram_by_block = bytearray([ord('$'),ord('R'),ord('H'),ord('B'),0,ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
get_peripherals_array = bytearray([ord('$'),ord('R'),ord('P'),ord('S'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
set_peripherals_array = bytearray([ord('$'),ord('S'),ord('P'),ord('S'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
write_eeprom_array = bytearray([ord('$'),ord('S'),ord('E'),ord('D'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])


tx_array = bytearray([ord('$'),ord('R'),ord('U'),ord('S'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('X'),ord('a'),ord('\n')])
rx_buffer = bytearray()

#histogram_data = np.zeros(4096)
histogram_data = array.array('i',(0 for i in range(0,4096)))
histogram_x_array = np.arange(4096)
histogram_line_width = 1

default_config_type = 2
default_config_breakdown = 32500000
default_config_max_bias = 45000000
default_config_tempco = 30000
default_config_overvoltage = 5000000
default_config_bias_temp = 25000
default_config_bias_corr_interval = 10000000
default_configindicator_level = 2500

CPS = 0
CPS_leveled = 0
temperature = 0
set_bias_voltage = 0
actual_bias_voltage = 0

vibrator_status = 0;
buzzer_status = 0;

EEPROM_write_size = ["8bit","16bit","32bit","64bit"]
EEPROM_chosen_size = StringVar(root)

device_is_present = 0

last_100_CPS = deque([0 for i in range(100)])

def serialRefreshPorts():
    print("refreshing ports")
    ports = glob.glob('/dev/tty[A-Za-z]*')
    print(ports)
    available_ports = OptionMenu(root,chosenport,*ports)
    available_ports.update()
    root.update()

def serialConnect():
    print("connecting to serial port "+str(chosenport.get()))
    ser.port = chosenport.get()
    ser.baudrate = 115200
    ser.timeout = 0.1
    ser.open()
    root.update()

def serialDisconnect():
    print("serial port "+str(chosenport.get())+" disconnecting")
    ser.close()
    root.update()

def checkSerialState():
    if ser.is_open == True:
        serial_indicator_canvas.itemconfig(serial_indicator,fill="green")
    else:
        serial_indicator_canvas.itemconfig(serial_indicator,fill="red")
    serial_indicator_canvas.update()
    #root.update()
    root.after(100,checkSerialState)


def checkDeviceConnected():
    global device_is_present
    if ser.is_open:
        tx_array = status_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
           device_present_canvas.itemconfig(device_present,fill="green")
           device_is_present = 1
        else:
           device_present_canvas.itemconfig(device_present,fill="red")
           device_is_present = 0
    else:
        device_present_canvas.itemconfig(device_present,fill="red")
        device_is_present = 0

    device_present_canvas.update()
    #root.update()
    root.after(200,checkDeviceConnected)

def readCPS():
    global CPS
    if ser.is_open and device_is_present == 1:
        tx_array = get_CPS_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('C') and rx_buffer[3] == ord('S'):
                CPS = (rx_buffer[5]<<8)+rx_buffer[4]
                #print(CPS)
                CPS_label.configure(text= ("CPS:\n"+str(CPS)))
                CPS_label.update()
                #root.update()
        last_100_CPS.append(CPS)
        last_100_CPS.popleft()
        #plotCPS()
    if ser.is_open and device_is_present == 1:
        tx_array = get_leveled_CPS_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('C') and rx_buffer[3] == ord('S'):
                CPS_leveled = (rx_buffer[5]<<8)+rx_buffer[4]
                #print(CPS_leveled)
                CPS_leveled_label.configure(text= ("CPS leveled:\n"+str(CPS_leveled)))
                CPS_leveled_label.update()
                #root.update()
    root.after(100,readCPS)

def readTemperature():
    if ser.is_open and device_is_present == 1:
        tx_array = get_temperature_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('D') and rx_buffer[3] == ord('T'):
                temperature = (rx_buffer[4]+(rx_buffer[5]<<8)+(rx_buffer[6]<<16)+(rx_buffer[7]<<24))-0x7fffffff
                #print(temperature)
                temperature_label.configure(text= ("Temperature:\n"+str(temperature/1000)))
                temperature_label.update()
                #root.update()
    root.after(1000,readTemperature)

def readSetBiasVoltage():
    if ser.is_open and device_is_present == 1:
        tx_array = get_set_bias_volt_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('B') and rx_buffer[3] == ord('V'):
                set_bias_voltage_uv = (rx_buffer[4]+(rx_buffer[5]<<8)+(rx_buffer[6]<<16)+(rx_buffer[7]<<24))
                set_bias_voltage = set_bias_voltage_uv/1000000
                #print(set_bias_voltage)
                set_bias_label.configure(text= ("Set bias:\n"+str(set_bias_voltage)))
                set_bias_label.update()
                #root.update()
    root.after(1000,readSetBiasVoltage)

def readMeasuredBiasVoltage():
    if ser.is_open and device_is_present == 1:
        tx_array = get_meas_bias_volt_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('B') and rx_buffer[3] == ord('V'):
                actual_bias_voltage_uv = (rx_buffer[4]+(rx_buffer[5]<<8)+(rx_buffer[6]<<16)+(rx_buffer[7]<<24))
                actual_bias_voltage = actual_bias_voltage_uv/1000000
                #print(actual_bias_voltage)
                actual_bias_label.configure(text= ("Actual bias:\n"+str(actual_bias_voltage)))
                actual_bias_label.update()
                #root.update()
    root.after(1000,readMeasuredBiasVoltage)

#cps_plot_fig,cps_plot_ax = Figure(figsize=(6,4),dpi=100)

def plotCPS():
    cps_plot_fig = Figure(figsize=(6,4),dpi=100)
    cps_plot = cps_plot_fig.add_subplot(111)
    cps_plot.plot(last_100_CPS)
    #cps_plot.
    cps_plot_canvas = FigureCanvasTkAgg(cps_plot_fig,master=root)
    cps_plot_canvas.draw()
    cps_plot_canvas.get_tk_widget().grid(row=3,column=1,columnspan=4,rowspan=4,padx=5,pady=5)

def readHistogram_single_index():
    histogram_index = histogram_index_entry.get()
    histogram_value = 0
    if ser.is_open and device_is_present == 1 and histogram_index.isnumeric():
        histogram_index = int(histogram_index)
        if histogram_index <0:
            histogram_index = 0
        if histogram_index >4095:
            histogram_index = 4095
        tx_array = get_histogram_array
        tx_array[4] = histogram_index & 0xff
        tx_array[5] = (histogram_index>>8) & 0xff
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)

        histogram_value = (rx_buffer[4]+(rx_buffer[5]<<8)+(rx_buffer[6]<<16)+(rx_buffer[7]<<24))

        returned_histogram_value_label.configure(text=("Index: " + str(histogram_index)+" Value: "+str(histogram_value)))
        returned_histogram_value_label.update()
        #root.update()

        #print(rx_buffer)

def readHistogram_full_obo():   #read one by one
    if ser.is_open and device_is_present == 1:
        for i in range(4096):
            tx_array = get_histogram_array
            tx_array[4] = i & 0xff
            tx_array[5] = (i>>8) & 0xff
            ser.flush()
            ser.write(tx_array)
            rx_buffer = ser.read(size=16)
            #print(rx_buffer)
            if len(rx_buffer) > 0:
                if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('H') and rx_buffer[3] == ord('G'):
                    histogram_data[i] = (rx_buffer[4]+(rx_buffer[5]<<8)+(rx_buffer[6]<<16)+(rx_buffer[7]<<24))
                    if(i%256==0):
                        print(i)

        histogram_plot_fig = Figure(figsize=(8,4),dpi=100)
        histogram_plot = histogram_plot_fig.add_subplot(111)
        histogram_plot.bar(histogram_x_array,histogram_data,histogram_line_width)
        histogram_plot_canvas = FigureCanvasTkAgg(histogram_plot_fig,master=root)
        histogram_plot_canvas.draw()
        histogram_plot_canvas.get_tk_widget().grid(row=3,column=5,columnspan=6,rowspan=4,padx=5,pady=5)

def readHistogram_full():
    if ser.is_open and device_is_present == 1:
        for i in range(32):
            print(str(i)+"/31")
            tx_array = get_histogram_by_block
            tx_array[4] = i & 0xff
            ser.flush()
            ser.write(tx_array)
            rx_buffer = ser.read(size=518)
            #print(rx_buffer)
            if len(rx_buffer) > 0:
                if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('H') and rx_buffer[3] == ord('B'):
                    for j in range(0,128):
                        histogram_data[(i*128)+j] = (rx_buffer[4+(4*j)]+(rx_buffer[5+(4*j)]<<8)+(rx_buffer[6+(4*j)]<<16)+(rx_buffer[7+(4*j)]<<24))



        histogram_plot_fig = Figure(figsize=(8,4),dpi=100)
        histogram_plot = histogram_plot_fig.add_subplot(111)
        histogram_plot.bar(histogram_x_array,histogram_data,histogram_line_width)
        histogram_plot_canvas = FigureCanvasTkAgg(histogram_plot_fig,master=root)
        histogram_plot_canvas.draw()
        histogram_plot_canvas.get_tk_widget().grid(row=3,column=5,columnspan=6,rowspan=4,padx=5,pady=5)

def readPeripheralStatus():
    global vibrator_status
    global buzzer_status
    if ser.is_open and device_is_present == 1:
        tx_array = get_peripherals_array
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        #print(rx_buffer)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('R') and rx_buffer[2] == ord('P') and rx_buffer[3] == ord('S'):
                vibrator_status = rx_buffer[4]
                buzzer_status = rx_buffer[5]
                #print(actual_bias_voltage)
                vibrator_status_label.configure(text= ("Vibrator:\n"+str(vibrator_status)))
                buzzer_status_label.configure(text= ("Buzzer:\n"+str(buzzer_status)))
                vibrator_status_label.update()
                buzzer_status_label.update()
                #root.update()
    root.after(1000,readPeripheralStatus)

def switchVibrator():
    global vibrator_status
    global buzzer_status
    if ser.is_open and device_is_present == 1:
        tx_array = set_peripherals_array
        tx_array[4] = not vibrator_status
        tx_array[9] = 1
        ser.flush()
        ser.write(tx_array)

def switchBuzzer():
    global vibrator_status
    global buzzer_status
    if ser.is_open and device_is_present == 1:
        tx_array = set_peripherals_array
        tx_array[5] = not buzzer_status
        tx_array[10] = 1
        ser.flush()
        ser.write(tx_array)

def writeEeprom(dest, addr, data):
    if ser.is_open and device_is_present == 1:
        dest = int(dest)
        addr = int(addr)
        data = int(data)
        if dest <0:
            dest = 0
        if dest >1:
            dest = 1
        if addr <0:
            addr = 0
        if addr >255:
            addr = 255
        if data <0:
            data = 0
        if data >255:
            data = 255
        tx_array = write_eeprom_array
        tx_array[4] = dest
        tx_array[5] = addr & 0xff
        tx_array[6] = (addr>>8) & 0xff
        tx_array[7] = data
        ser.flush()
        ser.write(tx_array)
        rx_buffer = ser.read(size=16)
        if len(rx_buffer) > 0:
            if rx_buffer[1] == ord('S') and rx_buffer[2] == ord('E') and rx_buffer[3] == ord('D'):
                print("data writen")
                return(1)
        else:
            return(0)
    else:
        return(0)

def writeEeprom_16bit(dest,addr,data):
    ret = 0
    if 1==1:
        dest = int(dest)
        addr = int(addr)
        data = int(data)
        if dest <0:
            dest = 0
        if dest >1:
            dest = 1
        if addr <0:
            addr = 0
        if addr >255:
            addr = 255
        if data <0:
            data = 0
        if data >65535:
            data = 65535
        ret = ret + writeEeprom(dest,addr,data & 0xff)
        ret = ret + writeEeprom(dest,addr+1,(data>>8) & 0xff)
    if ret>0:
        return(1)
    else:
        return(0)

def writeEeprom_32bit(dest,addr,data):
    ret = 0
    if 1==1:
        dest = int(dest)
        addr = int(addr)
        data = int(data)
        if dest <0:
            dest = 0
        if dest >1:
            dest = 1
        if addr <0:
            addr = 0
        if addr >255:
            addr = 255
        if data <0:
            data = 0
        if data >0xffffffff:
            data = 0xffffffff
        ret = ret + writeEeprom(dest,addr,data & 0xff)
        ret = ret + writeEeprom(dest,addr+1,(data>>8) & 0xff)
        ret = ret + writeEeprom(dest,addr+2,(data>>16) & 0xff)
        ret = ret + writeEeprom(dest,addr+3,(data>>24) & 0xff)
    if ret>0:
        return(1)
    else:
        return(0)

def writeEeprom_64bit(dest,addr,data):
    ret = 0
    if 1==1:
        dest = int(dest)
        addr = int(addr)
        data = int(data)
        if dest <0:
            dest = 0
        if dest >1:
            dest = 1
        if addr <0:
            addr = 0
        if addr >255:
            addr = 255
        if data <0:
            data = 0
        if data >0xffffffffffffffff:
            data = 0xffffffffffffffff
        ret = ret + writeEeprom(dest,addr,data & 0xff)
        ret = ret + writeEeprom(dest,addr+1,(data>>8) & 0xff)
        ret = ret + writeEeprom(dest,addr+2,(data>>16) & 0xff)
        ret = ret + writeEeprom(dest,addr+3,(data>>24) & 0xff)
        ret = ret + writeEeprom(dest,addr+4,(data>>32) & 0xff)
        ret = ret + writeEeprom(dest,addr+5,(data>>40) & 0xff)
        ret = ret + writeEeprom(dest,addr+6,(data>>48) & 0xff)
        ret = ret + writeEeprom(dest,addr+7,(data>>56) & 0xff)
    if ret>0:
        return(1)
    else:
        return(0)

def writeEepromBtn():
    size = EEPROM_chosen_size.get()
    dest = eeprom_dest_entry.get()
    addr = eeprom_addr_entry.get()
    data = eeprom_data_entry.get()
    if size == EEPROM_write_size[0]:
        #write 8bit number
        ret = writeEeprom(dest,addr,data)
    elif size == EEPROM_write_size[1]:
        #write 16bit number
        ret = writeEeprom_16bit(dest,addr,data)
    elif size == EEPROM_write_size[2]:
        #write 32bit number
        ret = writeEeprom_32bit(dest,addr,data)
    else:
        print("invalid size")
    if ret > 0:
        eeprom_write_successfull_label.configure(text=("Write successfull"))
        eeprom_write_successfull_label.update()
    else:
        eeprom_write_successfull_label.configure(text=("Write unsuccessfull"))
        eeprom_write_successfull_label.update()

def writeEepromDefaultBtn():
    ret = 0
    ret = ret + writeEeprom(0,2,0)#default buzzer state - 0
    ret = ret + writeEeprom(0,3,0)#default vibrator state - 0
    ret = ret + writeEeprom_64bit(0,4,1)#default vibrator state - 0
    ret = ret + writeEeprom(1,2,default_config_type)#default SiPM type - 0
    ret = ret + writeEeprom_32bit(1,3,default_config_breakdown)#default breakdown - 0
    ret = ret + writeEeprom_32bit(1,7,default_config_max_bias)#default vibrator state - 0
    ret = ret + writeEeprom_32bit(1,0x0b,default_config_tempco)#default vibrator state - 0
    ret = ret + writeEeprom_32bit(1,0x0f,default_config_overvoltage)
    ret = ret + writeEeprom_32bit(1,0x13,default_config_bias_temp)
    ret = ret + writeEeprom_32bit(1,0x17,default_config_bias_corr_interval)
    ret = ret + writeEeprom_32bit(1,0x1b,2500)
    print("Succesfull writes: "+str(ret)+"/11")

def saveHistogramBtn():
    filename = histogram_save_filename_entry.get()
    if filename !=0:
        with open(filename,'w',newline='') as file:
            writer = csv.writer(file)
            #for i in range(4096):
            #    writer.writerow(int(histogram_data[i]))
            writer.writerows(map(lambda x:[x],histogram_data))
    else:
        print("enter valid filename")

root.title("SiPM diag tool")
root.minsize(1600, 800)  # width, height
root.geometry("300x300+50+50")

refresh_serial_btn = Button(root, text="Refresh Ports", command=serialRefreshPorts, anchor="center")
refresh_serial_btn.grid(row=1,column=1,columnspan=1, padx=5, pady=5)

available_ports = OptionMenu(root,chosenport,*ports)
available_ports.grid(row=1,column=2,padx=5,pady=5)

connect_btn = Button(root, text="Connect", command=serialConnect, anchor="center")
connect_btn.grid(row=1,column=3,columnspan=1, padx=5, pady=5)

disconnect_btn = Button(root, text="Disconnect", command=serialDisconnect, anchor="center")
disconnect_btn.grid(row=1,column=4,columnspan=1, padx=5, pady=5)

serial_indicator_canvas = Canvas(root,width=70,height=50)
serial_indicator_canvas.grid(row=1,column=5,columnspan=1,rowspan=1,padx=5,pady=5)
serial_indicator = serial_indicator_canvas.create_rectangle(5,5,65,45)
serial_indicator_label = serial_indicator_canvas.create_text(35,25,text='serial\nstatus')

device_present_canvas = Canvas(root,width=70,height=50)
device_present_canvas.grid(row=1,column=6,columnspan=1,rowspan=1,padx=5,pady=5)
device_present = device_present_canvas.create_rectangle(5,5,65,45)
device_present_label = device_present_canvas.create_text(35,25,text='device\npresent')

vibrator_btn = Button(root, text="Vibrator", command=switchVibrator, anchor="center")
vibrator_btn.grid(row=1,column=7,columnspan=1, padx=5, pady=5)

buzzer_btn = Button(root, text="Buzzer", command=switchBuzzer, anchor="center")
buzzer_btn.grid(row=1,column=8,columnspan=1, padx=5, pady=5)

CPS_label = Label(root,text=("CPS:\n"+str(CPS)))
CPS_label.grid(row=3,column=1,columnspan=1,rowspan=1,padx=5,pady=5)

CPS_leveled_label = Label(root,text=("Dose:\n"+str(CPS)))
CPS_leveled_label.grid(row=3,column=2,columnspan=1,rowspan=1,padx=5,pady=5)

temperature_label = Label(root,text=("Temperature:\n"+str(temperature)))
temperature_label.grid(row=3,column=3,columnspan=1,rowspan=1,padx=5,pady=5)

set_bias_label = Label(root,text=("Set bias:\n"+str(set_bias_voltage)))
set_bias_label.grid(row=3,column=4,columnspan=1,rowspan=1,padx=5,pady=5)

actual_bias_label = Label(root,text=("Actual bias:\n"+str(actual_bias_voltage)))
actual_bias_label.grid(row=3,column=5,columnspan=1,rowspan=1,padx=5,pady=5)

vibrator_status_label = Label(root,text=("Vibrator:\n"+str(vibrator_status)))
vibrator_status_label.grid(row=3,column=6,columnspan=1,rowspan=1,padx=5,pady=5)

buzzer_status_label = Label(root,text=("Buzzer:\n"+str(buzzer_status)))
buzzer_status_label.grid(row=3,column=7,columnspan=1,rowspan=1,padx=5,pady=5)

cps_plot_fig = Figure(figsize=(6,4),dpi=100)
cps_plot = cps_plot_fig.add_subplot(111)
cps_plot.plot(last_100_CPS)
cps_plot_canvas = FigureCanvasTkAgg(cps_plot_fig,master=root)
cps_plot_canvas.draw()
cps_plot_canvas.get_tk_widget().grid(row=4,column=1,columnspan=4,rowspan=1,padx=5,pady=5)

histogram_index_entry = Entry(root)
histogram_index_entry.grid(row=9,column=1,columnspan=1, padx=5, pady=5)

get_histogram_btn = Button(root, text="Histogram", command=readHistogram_single_index, anchor="center")
get_histogram_btn.grid(row=9,column=2,columnspan=1, padx=5, pady=5)

returned_histogram_value_label = Label(root,text=("Index: x Value: x"))
returned_histogram_value_label.grid(row=8,column=4,columnspan=1,rowspan=1,padx=5,pady=5)

histogram_plot_fig = Figure(figsize=(8,4),dpi=100)
histogram_plot = histogram_plot_fig.add_subplot(111)
histogram_plot.bar(histogram_x_array,histogram_data,histogram_line_width)
histogram_plot_canvas = FigureCanvasTkAgg(histogram_plot_fig,master=root)
histogram_plot_canvas.draw()
histogram_plot_canvas.get_tk_widget().grid(row=4,column=5,columnspan=4,rowspan=4,padx=5,pady=5)

get_full_histogram_btn = Button(root, text="Histogram full", command=readHistogram_full, anchor="center")
get_full_histogram_btn.grid(row=9,column=5,columnspan=1, padx=5, pady=5)

save_full_histogram_btn = Button(root, text="save histogram", command=saveHistogramBtn, anchor="center")
save_full_histogram_btn.grid(row=9,column=6,columnspan=1, padx=5, pady=5)
histogram_save_label = Label(root,text=("File name:"))
histogram_save_label.grid(row=9,column=7,columnspan=1,rowspan=1,padx=5,pady=5)
histogram_save_filename_entry = Entry(root)
histogram_save_filename_entry.grid(row=9,column=8,columnspan=1, padx=5, pady=5)

eeprom_dest_label = Label(root,text=("size"))
eeprom_dest_label.grid(row=10,column=1,columnspan=1,rowspan=1,padx=5,pady=5)
eeprom_dest_label = Label(root,text=("destination"))
eeprom_dest_label.grid(row=10,column=2,columnspan=1,rowspan=1,padx=5,pady=5)
eeprom_addr_label = Label(root,text=("address"))
eeprom_addr_label.grid(row=10,column=3,columnspan=1,rowspan=1,padx=5,pady=5)
eeprom_data_label = Label(root,text=("data"))
eeprom_data_label.grid(row=10,column=4,columnspan=1,rowspan=1,padx=5,pady=5)

EEPROM_write_size_chooser = OptionMenu(root,EEPROM_chosen_size, *EEPROM_write_size)
EEPROM_write_size_chooser.grid(row=11,column=1,padx=5,pady=5)
eeprom_dest_entry = Entry(root)
eeprom_dest_entry.grid(row=11,column=2,columnspan=1, padx=5, pady=5)
eeprom_addr_entry = Entry(root)
eeprom_addr_entry.grid(row=11,column=3,columnspan=1, padx=5, pady=5)
eeprom_data_entry = Entry(root)
eeprom_data_entry.grid(row=11,column=4,columnspan=1, padx=5, pady=5)
eeprom_write_btn = Button(root, text="EEPROM Data write", command=writeEepromBtn, anchor="center")
eeprom_write_btn.grid(row=11,column=5,columnspan=1, padx=5, pady=5)
eeprom_write_successfull_label = Label(root,text=("Write xxxxxxxx"))
eeprom_write_successfull_label.grid(row=10,column=6,columnspan=1,rowspan=1,padx=5,pady=5)

eeprom_write_btn = Button(root, text="Default EEPROM", command=writeEepromDefaultBtn, anchor="center")
eeprom_write_btn.grid(row=11,column=7,columnspan=1, padx=5, pady=5)

device_is_present = 0

root.after(0,checkSerialState)
root.after(0,checkDeviceConnected)
root.after(0,readCPS)
root.after(0,readTemperature)
root.after(0,readSetBiasVoltage)
root.after(0,readMeasuredBiasVoltage)
root.after(0,readHistogram_full)
root.after(0,readPeripheralStatus)
root.mainloop()