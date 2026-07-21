/// Interface 基础测试: signal bundle + modport
interface bus_if(input logic clk);
    logic [7:0] data;
    logic valid;

    modport master(input clk, output data, valid);
    modport slave(input clk, data, valid);
endinterface

module top;
    logic clk;
    bus_if intf(clk);

    initial begin
        clk = 0;
        intf.data = 8'hA5;
        intf.valid = 1;
        #1;
        $display("data=%h valid=%b", intf.data, intf.valid);
        $finish;
    end
endmodule
