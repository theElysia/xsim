module and_gate_tb;
    reg  [7:0] a, b;
    wire [7:0] y;
    assign y = a & b;

    initial begin
        a = 8'h0F; b = 8'hFF;
        #1 $display("%h", y);
        a = 8'h55; b = 8'hAA;
        #1 $display("%h", y);
        $finish;
    end
endmodule
