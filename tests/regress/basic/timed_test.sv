module timed_test;
    reg [7:0] val;
    initial begin
        val = 8'h0F;
        #5 val = 8'h55;
        $finish;
    end
endmodule
